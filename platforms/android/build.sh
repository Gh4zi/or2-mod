#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${ANDROID_NDK_HOME:?Point ANDROID_NDK_HOME to an Android NDK installation}"
tools="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
abi=arm64-v8a
out="$PWD/work/android"
jni="$out/jni/$abi"
mkdir -p "$jni"
rev=8236e01a9f758d15927624925c6043f84d8a261f
if [[ ! -d $out/SDL/.git ]]; then
    git clone --depth 1 --branch release-2.30.12 https://github.com/libsdl-org/SDL.git "$out/SDL"
fi
test "$(git -C "$out/SDL" rev-parse HEAD)" = "$rev"
"$ANDROID_NDK_HOME/ndk-build" -C "$out/SDL" NDK_PROJECT_PATH=. APP_BUILD_SCRIPT=Android.mk \
    APP_MODULES=SDL2 APP_ABI="$abi" APP_PLATFORM=android-28 APP_SUPPORT_FLEXIBLE_PAGE_SIZES=true \
    NDK_OUT="$out/sdl-build" NDK_LIBS_OUT="$out/jni" -j"${OR2_BUILD_JOBS:-4}"
if [[ ! -s "$jni/libSDL2.so" ]]; then
    echo "ndk-build did not install $jni/libSDL2.so" >&2
    exit 1
fi
premake5 --port=android gmake2
make -C build/android config=release -j"${OR2_BUILD_JOBS:-4}" \
    CXX="${OR2_CXX_LAUNCHER:+$OR2_CXX_LAUNCHER }$tools/aarch64-linux-android28-clang++" CC="$tools/aarch64-linux-android28-clang" AR="$tools/llvm-ar"
# Gradle packages prebuilt JNI libraries, so stage the matching NDK runtime too.
runtime="$tools/../sysroot/usr/lib/aarch64-linux-android/libc++_shared.so"
cp build/android/bin/Release/libmain.so "$runtime" "$jni/"
"$tools/llvm-readelf" -h "$jni/libmain.so" | grep 'Machine:.*AArch64'
# Catch direct ARM physical timer reads even when inlined into a game loader.
"$tools/llvm-objdump" -d --no-show-raw-insn "$jni/libmain.so" | awk '
    tolower($0) ~ /mrs[[:space:]].*cntpct_el0/ {
        if (!found++) print "Unsafe Android timer instruction: " $0 > "/dev/stderr"
    }
    END { if (found) exit 1 }
'
gradle --no-daemon -p platforms/android assembleDebug
mkdir -p work/deliver/android
apk=(platforms/android/build/outputs/apk/debug/*.apk)
test "${#apk[@]}" = 1
for lib in main SDL2 c++_shared; do unzip -t "${apk[0]}" "lib/$abi/lib$lib.so"; done
cp "${apk[0]}" work/deliver/android/OR2-Mod-debug.apk
