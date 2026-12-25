#!/bin/bash
# host_tree.sh [DEST]: the host_nro check tree (~/or2perf by default) with the Vita's modified copies:
# the repo's src/, platforms/switch/source, tests and CMakeLists synced, platforms/vita/opt/patches (+ host/) applied,
# platforms/vita/opt/src added, render_worker.cpp added to the host targets. Then: ninja host_nro in DEST/build-prof.
set -e
R=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)
D=${1:-$HOME/or2perf}
mkdir -p "$D/platforms/switch" "$D/tools"
rsync -rl --checksum --delete "$R/src/" "$D/src/"; rsync -rl --checksum "$R/platforms/switch/source/" "$D/platforms/switch/source/"; rsync -rl --checksum "$R/tools/tests/" "$D/tools/tests/"   # no -t: changed files get a new mtime (ninja rebuilds)
cp "$R/CMakeLists.txt" "$D/CMakeLists.txt"
python3 "$R/platforms/vita/opt/apply_patches.py" "$R" "$D" --host
cp -r "$R/platforms/vita/opt/src/platform" "$D/src/client/game/"
cp -r "$R/platforms/vita/opt/src/runtime" "$D/src/client/loader/"   # platform/, runtime/
cp -r "$R/platforms/vita/opt/host_src/." "$D/src/client/game/"   # the ATRAC3 decoder stub (no FFmpeg on the host)
python3 - "$D/CMakeLists.txt" <<'PY'
import sys
p=sys.argv[1]; s=open(p,'rb').read().decode()
s=s.replace('src/client/game/platform/pc_render_flush.cpp ','src/client/game/platform/pc_render_flush.cpp src/client/game/platform/render_worker.cpp ')
s=s.replace('  src/client/game/platform/pc_render_flush.cpp\r\n','  src/client/game/platform/pc_render_flush.cpp src/client/game/platform/render_worker.cpp\r\n')
s=s.replace('  src/client/game/platform/pc_render_flush.cpp\n','  src/client/game/platform/pc_render_flush.cpp src/client/game/platform/render_worker.cpp\n')
# the Vita sources the patched files call (platforms/vita/opt/src, host_src)
s+=('\nif(TARGET host_nro)\n  target_sources(host_nro PRIVATE src/client/game/platform/vita_audio_lock.cpp src/client/game/platform/vita_audio_options.cpp'
    ' src/client/game/platform/vita_at3_stub.cpp src/client/game/platform/psp_stage_data.cpp src/client/game/platform/psp_stage_runtime.cpp src/client/game/platform/vita_actor_pack.cpp)\nendif()\n')
open(p,'wb').write(s.encode())
PY
