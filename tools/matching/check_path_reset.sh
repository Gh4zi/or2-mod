#!/bin/sh
# Independent x86 codegen check for the cached path reset, outside VC7.1 LTCG.
set -eu
cd "$(dirname "$0")"
ref=${1:?pass absolute path to the analysis PE}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
g++ -m32 -O2 -fno-pic -ffunction-sections -Idata/include -DSTREAM_JOBS_RUNNER \
    -D__cdecl= '-D__stdcall=__attribute__((stdcall))' \
    -c data/src/m4/stream_jobs.cpp -o "$tmp/jobs.o"
ld -m elf_i386 --gc-sections --defsym=g_95b008=0x95b008 -Ttext=0x424080 \
    -e _Z10FUN_424080v "$tmp/jobs.o" -o "$tmp/jobs"
objcopy -O binary -j .text "$tmp/jobs" "$tmp/code"
python3 - "$ref" "$tmp/code" <<'PY'
import hashlib
import pathlib
import sys

pe, code = (pathlib.Path(p).read_bytes() for p in sys.argv[1:])
if hashlib.sha256(pe).hexdigest() != "8e564ef6425f4048c4d5a0c065632064b2b44e4072391ef99d9bc79774c27b51":
    sys.exit("Unexpected analysis PE")
# This PE maps .text from file offset 0x400 to VA 0x401000.
start = 0x400 + 0x424080 - 0x401000
expected = pe[start:start + 8]
if code != expected:
    sys.exit(f"0x424080 DIFF: expected {expected.hex()}, got {code.hex()}")
print("0x424080 GCC i386: 8/8 bytes identical")
PY
