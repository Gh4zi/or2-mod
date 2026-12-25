#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
: "${DEVKITPRO:?Set DEVKITPRO to the devkitPro installation}"
export DEVKITA64="${DEVKITA64:-$DEVKITPRO/devkitA64}"
export PATH="$DEVKITA64/bin:$DEVKITPRO/tools/bin:$PATH"
jobs=${OR2_BUILD_JOBS:-4}
out="$PWD/work/deliver/switch"
romfs="$PWD/work/switch/build/build-native/romfs"
mkdir -p "$out"
# Retain the SDK shader rules and RomFS packer, compile all C++ via Premake.
make -C platforms/switch -j"$jobs" audit-shaders NATIVE_RENDERER=1 RELEASE=1 SWITCH_WORK=../../work/switch
premake5 --port=switch gmake2
make -C build/switch -j"$jobs" config=release CXX=aarch64-none-elf-g++ AR=aarch64-none-elf-gcc-ar
aarch64-none-elf-g++ -specs="$DEVKITPRO/libnx/switch.specs" -march=armv8-a+crc+crypto \
    -mtune=cortex-a57 -mtp=soft -fPIE -O3 -flto="$jobs" -Wl,--gc-sections,-u,main \
    -L"$DEVKITPRO/portlibs/switch/lib" -L"$DEVKITPRO/libnx/lib" \
    -Wl,--start-group build/switch/bin/Release/libor2-console.a -ldeko3d -lvorbisfile \
    -lvorbis -logg -lavformat -lavcodec -lswscale -lswresample -lavutil -ldav1d -lbz2 \
    -ljpeg -lnx -lz -lm -Wl,--end-group -o "$out/OR2-Mod.elf"
nacptool --create OR2-Mod r4dius 0.9 "$out/OR2-Mod.nacp"
elf2nro "$out/OR2-Mod.elf" "$out/OR2-Mod.nro" --icon=platforms/switch/icon.jpg \
    --nacp="$out/OR2-Mod.nacp" --romfsdir="$romfs"
