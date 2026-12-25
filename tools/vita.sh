#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
: "${VITASDK:?Set VITASDK before building the Vita port}"
cmake -S platforms/vita -B build/vita -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
    -DOR2_VITA_FFMPEG="${OR2_VITA_FFMPEG:-$PWD/build-vita-deps/ffmpeg}" \
    -DCMAKE_BUILD_TYPE=Release
cmake --build build/vita --parallel "${OR2_BUILD_JOBS:-4}"
