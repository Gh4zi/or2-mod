#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
: "${VITASDK:?Set VITASDK before building the Vita port}"
export PATH="$VITASDK/bin:$PATH"
export OR2_VITA_FFMPEG="${OR2_VITA_FFMPEG:-$PWD/build-vita-deps/ffmpeg}"
out="$PWD/build/vita"
gen="$out/generated"
mkdir -p "$gen" work/deliver/vita
for lib in avformat avcodec swscale swresample avutil; do
    if [[ ! -s "$OR2_VITA_FFMPEG/lib/lib$lib.a" ]]; then
        echo "Missing lib$lib.a in $OR2_VITA_FFMPEG/lib. Run platforms/vita/tools/build-ffmpeg.sh first." >&2
        exit 1
    fi
done
if [[ ${OR2_VITA_OPT:-OFF} == ON ]]; then
    python3 platforms/vita/opt/apply_patches.py "$PWD" "$out/opt"
fi
# A change of overlay mode changes both macros and header search order.
mode=${OR2_VITA_OPT:-OFF}
if [[ ! -f "$out/.mode" || $(cat "$out/.mode") != "$mode" ]]; then
    rm -rf "$out/obj" "$out/bin"
    echo "$mode" > "$out/.mode"
fi
python3 platforms/vita/tools/glsl_to_cg.py platforms/switch/shaders "$gen/vita_blobs.inc"
python3 platforms/vita/tools/make_livearea.py assets/branding/icon.png assets/branding/bg.png "$gen"
# Reserve space for the module header inserted by vita-elf-create.
arm-vita-eabi-ld --verbose | awk '/^=+$/ {part++; next} part == 1' |
    sed 's/\. = DATA_SEGMENT_ALIGN (/\. = . + 0x2000;\n  . = DATA_SEGMENT_ALIGN (/' > "$gen/vita.ld"
grep -q ' + 0x2000;' "$gen/vita.ld"
premake5 --port=vita gmake2
make -k -C "$out" config=release -j"${OR2_BUILD_JOBS:-4}" CXX="${OR2_CXX_LAUNCHER:+$OR2_CXX_LAUNCHER }arm-vita-eabi-g++" AR=arm-vita-eabi-ar
gl=(-lvitaGL)
if [[ -n ${OR2_VITA_VITAGL:-} ]]; then gl=("$OR2_VITA_VITAGL/lib/libvitaGL.a"); fi
arm-vita-eabi-g++ -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb \
    -Wl,--gc-sections,-Map="$out/OR2-Mod.map",-T,"$gen/vita.ld" -L"$OR2_VITA_FFMPEG/lib" \
    -Wl,-u,main -Wl,--start-group "$out/bin/Release/libor2-console.a" "${gl[@]}" \
    -lvitashark -lSceShaccCgExt -lmathneon -ltaihen_stub -lSceShaccCg_stub \
    -lavformat -lavcodec -lswscale -lswresample -lavutil -lvorbisfile -lvorbis -logg -lz -lm \
    -lSceAppMgr_stub -lSceAppUtil_stub -lSceAudio_stub -lSceCommonDialog_stub -lSceCtrl_stub \
    -lSceDisplay_stub -lSceGxm_stub -lSceSysmem_stub -lSceIme_stub -lSceKernelDmacMgr_stub \
    -lSceNet_stub -lSceNetCtl_stub -lSceSysmodule_stub -lSceHttp_stub -lSceSsl_stub \
    -lScePower_stub -lSceTouch_stub -lSceLibKernel_stub -lSceRtc_stub -lSceMotion_stub \
    -Wl,--end-group -Wl,--whole-archive -lpthread -Wl,--no-whole-archive -o "$out/OR2-Mod.elf"
vita-elf-create "$out/OR2-Mod.elf" "$out/OR2-Mod.velf"
vita-make-fself -s "$out/OR2-Mod.velf" "$out/eboot.bin"
vita-mksfoex -s TITLE_ID=ORUN20060 -s APP_VER=01.00 -d ATTRIBUTE2=12 OR2-Mod "$out/param.sfo"
assets=()
for file in icon0.png livearea/contents/{bg.png,startup.png,template.xml}; do
    assets+=(-a "$gen/sce_sys/$file=sce_sys/$file")
done
vita-pack-vpk -s "$out/param.sfo" -b "$out/eboot.bin" "${assets[@]}" work/deliver/vita/OR2-Mod.vpk
python3 tools/verify_package.py work/deliver/vita/OR2-Mod.vpk
