#!/usr/bin/env bash
# Run in Linux or WSL. PS4 packaging uses the Windows tool under WSL.
set -euo pipefail
cd "$(dirname "$0")/.."
target=${1:-}
mode=${2:-all}
case "$target:$mode" in
    ps4:all|ps4:package|ps5:all|ps5:package|ps5:software) ;;
    *) echo 'Usage: bash tools/console.sh ps4|ps5 [all|package|software]' >&2; exit 2 ;;
esac
if [[ $target == ps4 ]]; then
    if [[ $mode == all ]]; then
        bash tools/setup_ps4_sdk.sh
        bash tools/build_ps4.sh
    fi
    pkg=${OR2_PS4_BUILD_ROOT:-"$PWD/work/ps4"}/build/pkg
    out=${OR2_PS4_OUTPUT_ROOT:-"$PWD/work/deliver/ps4"}
    base=${OR2_PS4_TOOL_ROOT:-"$HOME/.local/share/outrun-ps4"}
    tool="$base/OpenOrbis/PS4Toolchain/bin/windows/PkgTool.Core.exe"
    [[ -f $pkg/pkg.gp4 && -f $tool && -f $out/eboot.bin ]] || { echo 'Missing PS4 title or PkgTool' >&2; exit 1; }
    temp=$(mktemp -d "$pkg/output.XXXXXX")
    temp=$(realpath "$temp")
    trap 'rm -rf "$temp"' EXIT
    (cd "$pkg" && WSLENV="DOTNET_ROLL_FORWARD${WSLENV:+:$WSLENV}" DOTNET_ROLL_FORWARD=Major "$tool" pkg_build pkg.gp4 "$(wslpath -w "$temp")")
    shopt -s nullglob
    packages=("$temp"/*.pkg)
    [[ ${#packages[@]} == 1 ]]
    mv "${packages[0]}" "$out/OutRun2006-PS4.pkg"
    (cd "$out" && sha256sum OutRun2006-PS4.pkg eboot.bin > SHA256SUMS)
else
    if [[ $mode != package ]]; then
        bash tools/setup_ps5_sdk.sh
        bash tools/build_ps5.sh
        if [[ $mode == software ]]; then exit 0; fi
        bash tools/setup_ps5_vulkan.sh
        bash tools/build_ps5_vulkan.sh
    fi
    out=${OR2_PS5_OUTPUT_ROOT:-"$PWD/work/deliver/ps5"}
    title=${OR2_PS5_TITLE_PATH:-"$out/vulkan/PPSA99106"}
    output=${OR2_PS5_PACKAGE_PATH:-"$out/OutRun2006-PS5.pkg"}
    [[ -s $title/eboot.bin ]] || { echo "Missing $title/eboot.bin" >&2; exit 1; }
    bash tools/setup_ps5_pkg_tools.sh
    if command -v dotnet >/dev/null; then
        dotnet run -c Release --project tools/ps5_pkg/OutRunPs5Pkg.csproj -- "$title" "$output"
    else
        dotnet.exe run -c Release --project tools/ps5_pkg/OutRunPs5Pkg.csproj -- "$(wslpath -w "$title")" "$(wslpath -w "$output")"
    fi
    test -s "$output"
fi
