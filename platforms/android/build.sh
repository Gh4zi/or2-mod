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
# Cross-compile static codecs so the APK never depends on host libraries.
prefix="$out/codecs"
build_codec() {
    local name="$1" url="$2" digest="$3"
    local archive="$out/$name.tar.gz"
    curl -fsSL --retry 3 "$url" -o "$archive"
    echo "$digest  $archive" | sha256sum -c -
    tar -xzf "$archive" -C "$out"
}
build_codec libogg-1.3.5 https://downloads.xiph.org/releases/ogg/libogg-1.3.5.tar.gz \
    0eb4b4b9420a0f51db142ba3f9c64b333f826532dc0f48c6410ae51f4799b664
build_codec libvorbis-1.3.7 https://downloads.xiph.org/releases/vorbis/libvorbis-1.3.7.tar.gz \
    0e982409a9c3fc82ee06e08205b1355e5c6aa4c36bca58146ef399621b0ce5ab
(
    mkdir -p "$prefix/include/ogg" "$prefix/lib" "$prefix/objects"
    cd "$prefix/objects"
    ogg="$out/libogg-1.3.5"
    vorbis="$out/libvorbis-1.3.7"
    cp "$ogg/include/ogg/"*.h "$prefix/include/ogg/"
    cp -R "$vorbis/include/vorbis" "$prefix/include/"
    cat > "$prefix/include/ogg/config_types.h" <<'EOF'
#pragma once
#include <stdint.h>
typedef int16_t ogg_int16_t;
typedef uint16_t ogg_uint16_t;
typedef int32_t ogg_int32_t;
typedef uint32_t ogg_uint32_t;
typedef int64_t ogg_int64_t;
typedef uint64_t ogg_uint64_t;
EOF
    compile=("$tools/aarch64-linux-android28-clang" -O3 -fPIC -I"$prefix/include" -I"$vorbis/lib" -c)
    "${compile[@]}" "$ogg/src/"{bitwise,framing}.c
    "$tools/llvm-ar" rcs ../lib/libogg.a bitwise.o framing.o
    sources=(mdct smallft block envelope window lsp lpc analysis synthesis psy info floor1 floor0 res0 mapping0 registry codebook sharedbook lookup bitrate)
    for unit in "${sources[@]}" vorbisfile; do
        "${compile[@]}" "$vorbis/lib/$unit.c"
    done
    "$tools/llvm-ar" rcs ../lib/libvorbis.a "${sources[@]/%/.o}"
    "$tools/llvm-ar" rcs ../lib/libvorbisfile.a vorbisfile.o
)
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
