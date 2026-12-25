#!/bin/bash
# host_tree.sh [DEST]: the host_nro check tree (~/or2perf by default) with the Vita's modified copies:
# Copy the Premake host suite, then apply the Vita overlays.
set -e
R=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)
D=${1:-$HOME/or2perf}
mkdir -p "$D/platforms/switch" "$D/tools"
rsync -rl --checksum --delete "$R/src/" "$D/src/"; rsync -rl --checksum "$R/platforms/switch/source/" "$D/platforms/switch/source/"; rsync -rl --checksum "$R/tools/tests/" "$D/tools/tests/"   # no -t: changed files get a new mtime (ninja rebuilds)
cp "$R/premake5.lua" "$D/"
cp -r "$R/tools/premake" "$D/tools/"
python3 "$R/platforms/vita/opt/apply_patches.py" "$R" "$D" --host
cp -r "$R/platforms/vita/opt/src/platform" "$D/src/client/game/"
cp -r "$R/platforms/vita/opt/src/runtime" "$D/src/client/loader/"   # platform/, runtime/
cp -r "$R/platforms/vita/opt/host_src/." "$D/src/client/game/"   # the ATRAC3 decoder stub (no FFmpeg on the host)
cd "$D"
OR2_VITA_HOST=1 OR2_TEST_BUILD=build-prof premake5 --suite gmake2
make -C build-prof config=release host_nro
