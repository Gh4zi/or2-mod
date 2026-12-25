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
cmake -S "$out/SDL" -B "$out/sdl-build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-28 -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON \
    -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF
cmake --build "$out/sdl-build" --target SDL2 --parallel "${OR2_BUILD_JOBS:-4}"
cp "$out/sdl-build/libSDL2.so" "$jni/"
premake5 --port=android gmake2
make -C build/android config=release -j"${OR2_BUILD_JOBS:-4}" \
    CXX="$tools/aarch64-linux-android28-clang++" CC="$tools/aarch64-linux-android28-clang" AR="$tools/llvm-ar"
cp build/android/bin/Release/libmain.so "$jni/"
"$tools/llvm-readelf" -h "$jni/libmain.so" | grep 'Machine:.*AArch64'
gradle --no-daemon -p platforms/android assembleDebug
mkdir -p work/deliver/android
apk=(platforms/android/build/outputs/apk/debug/*.apk)
test "${#apk[@]}" = 1
for lib in main SDL2; do unzip -t "${apk[0]}" "lib/$abi/lib$lib.so"; done
cp "${apk[0]}" work/deliver/android/OR2-Mod-debug.apk
