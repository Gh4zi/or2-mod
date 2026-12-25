#!/usr/bin/env bash
# PS4 title: eboot.bin (OpenOrbis fSELF) and a fake package for GoldHEN-style
# homebrew installers. Run inside Ubuntu WSL after tools/setup_ps4_sdk.sh.
# OR2_PS4_VULKAN=OFF builds the CPU renderer instead of RADV.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
base=${OR2_PS4_TOOL_ROOT:-"$HOME/.local/share/outrun-ps4"}
bundle=${OR2_PS4_SDK:-"$base/orbis-sdk-v1"}
toolchain="$bundle/sdk"
ports=${OR2_PS4_PORTS:-"$base/ports"}
test -f "$toolchain/link.x" || { printf 'Install the toolchain with tools/setup_ps4_sdk.sh\n' >&2;exit 1; }
build="${OR2_PS4_BUILD_ROOT:-$root/work/ps4}/build"
out=${OR2_PS4_OUTPUT_ROOT:-"$root/work/deliver/ps4"}
title_id=ORCC20060
content_id=IV0000-${title_id}_00-OUTRUN2006C2C000
version=1.00
if [[ ${OR2_BUILD_SYSTEM:-premake} == cmake ]]; then
    cmake -S "$root/platforms/ps4/title" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$bundle/toolchain/orbis-sdk.cmake" -DOR2_PS4_PORTS="$ports" -DOR2_PS4_VULKAN="${OR2_PS4_VULKAN:-ON}" -DOR2_PS4_VK_PROFILE_CACHES="${OR2_PS4_VK_PROFILE_CACHES:-}"
    cmake --build "$build" -j "${OR2_BUILD_JOBS:-16}"

else
    export OR2_PS4_SDK="$bundle" OR2_PS4_PORTS="$ports"
    mkdir -p "$build" "$root/build/ps4/generated"
    compat="$bundle/orbis-compat"
    vulkan=()
    if [[ ${OR2_PS4_VULKAN:-ON} != OFF ]]; then
        profiles=()
        IFS=';' read -ra caches <<< "${OR2_PS4_VK_PROFILE_CACHES:-}"
        for cache in "${caches[@]}"; do profiles+=(--profile-cache "$cache"); done
        python3 "$root/tools/compile_vulkan_shaders.py" "$root/build/ps4/generated/pc_vk_shaders.hpp" "${profiles[@]}"
        vulkan=(-Wl,--whole-archive "$bundle/mesa/build-orbis/src/amd/vulkan/libvulkan_radeon.a" -Wl,--no-whole-archive -lSceGnmDriver)
    fi
    (cd "$root" && premake5 --port=ps4 gmake2)
    make -C "$root/build/ps4" config=release -j"${OR2_BUILD_JOBS:-4}" CXX=clang++ AR=llvm-ar
    clang++ --target=x86_64-pc-freebsd12-elf -nostdlib -fuse-ld=lld -pie -Wl,-m,elf_x86_64 \
        -Wl,--script="$compat/cmake/orbis-tls.ld" -Wl,--eh-frame-hdr -Wl,--no-rosegment \
        -L"$ports/lib" -L"$toolchain/lib" -Wl,--whole-archive "$compat/build/liborbis-compat.a" \
        -Wl,--no-whole-archive -Wl,-u,main -Wl,--start-group "$root/build/ps4/bin/Release/libor2-console.a" \
        "${vulkan[@]}" -lavformat -lavcodec -lswscale -lswresample -lavutil -lvorbisfile -lvorbis -logg -lz \
        -lSDL2 -lc++abi -lunwind -lm -lpthread -lSceVideoOut -lSceAudioOut -lScePad -lSceUserService \
        -lSceSysmodule -lSceNet -lSceNetCtl -lSceHttp -lSceSsl "$toolchain/lib/libclang_rt.builtins-x86_64.a" \
        -lc -lkernel -lc++ -Wl,--end-group "$toolchain/lib/crt1.o" -o "$build/OutRun2006-PS4.elf"
fi

# Package tree (pkg.gp4): eboot.bin and sce_sys (param.sfo, icon). No system
# modules (the console's own are used) and no game data: the title reads the
# player's files.
bin="$toolchain/bin/linux"
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1 OO_PS4_TOOLCHAIN="$toolchain"
pkg="$build/pkg"
rm -rf "$pkg";mkdir -p "$pkg/sce_sys"
"$bin/create-fself" -in="$build/OutRun2006-PS4.elf" -out="$build/OutRun2006-PS4.oelf" --eboot "$pkg/eboot.bin" --paid 0x3800000000000011
cp "$root/platforms/ps5/sce_sys/icon0.png" "$pkg/sce_sys/icon0.png"
# The backgrounds (dotnet run --project tools/artwork from bg.png), when present.
for asset in pic0.png pic1.png;do
    if [[ -f $root/platforms/ps4/sce_sys/$asset ]];then cp "$root/platforms/ps4/sce_sys/$asset" "$pkg/sce_sys/";fi
done
sfo="$pkg/sce_sys/param.sfo"
"$bin/PkgTool.Core" sfo_new "$sfo"
entry(){ "$bin/PkgTool.Core" sfo_setentry "$sfo" "$1" --type "$2" --maxsize "$3" --value "$4"; }
entry APP_TYPE Integer 4 1
entry APP_VER Utf8 8 "$version"
entry ATTRIBUTE Integer 4 0
entry CATEGORY Utf8 4 gd
entry CONTENT_ID Utf8 48 "$content_id"
entry DOWNLOAD_DATA_SIZE Integer 4 0
entry SYSTEM_VER Integer 4 0
entry TITLE Utf8 128 "OutRun 2006: Coast 2 Coast${OR2_PS4_TITLE_SUFFIX:-}"
entry TITLE_ID Utf8 12 "$title_id"
entry VERSION Utf8 8 "$version"
(cd "$pkg" && files=$(find eboot.bin sce_sys -type f | sort | tr '\n' ' ') \
    && "$bin/create-gp4" -out pkg.gp4 --content-id="$content_id" --files "$files")
mkdir -p "$out"
cp "$pkg/eboot.bin" "$out/eboot.bin"
cp "$root/platforms/ps4/README.md" "$out/README.md"
# The package itself is built on Windows (bash tools/console.sh ps4 package): the
# toolchain's Linux PkgTool needs an OpenSSL 1.x that current Ubuntu lacks.
printf 'PS4 package tree: %s\n' "$pkg"
