# Decompilation progress (decomp branch)

Per-batch record of verification work on the `decomp` branch. Binary coverage totals live in
the matching report: [`tools/matching/data/PROGRESS.md`](../../tools/matching/data/PROGRESS.md).
Behavioural test results below are kept separate from binary coverage; no function in this
batch is byte matched.

## Continuous work window (updated handoff, commits `a82f35e`, `7ed2662`)

- UTC start: `2026-12-25 23:05 UTC`
- Latest checkpoint: `2026-12-26 01:15 UTC` — matching toolchain restored (VC 13.10.3052
  Toolkit 2003) and coverage measured.
- Totals since the 2026-12-25 priority update:
  - newly reconstructed functions: **21** (`FUN_4664b0`, `FUN_4665e0`, `FUN_466dd0`,
    `FUN_467a50`, `FUN_42e490`, `FUN_42e4f0`, `FUN_42e850`, `FUN_42e8c0`, `FUN_42e9c0`,
    `FUN_42eac0`, `FUN_42fe20`, `FUN_430090`, `FUN_430120`, `FUN_423400`, `FUN_423f90`,
    `FUN_424430`, `FUN_4244f0`, `FUN_424580`, `FUN_42a0a0`, `FUN_438d10`, `FUN_4b0780`;
    4,710 recorded bytes);
  - newly byte-matched functions among them: **1** (`FUN_4b0780`, 5 bytes); the other 20
    remain behaviour tested WIP (diffs listed below) to be worked toward byte matches;
  - measured byte-matched coverage now (regenerated `tools/matching/data/PROGRESS.md`):
    **5,011 / 7,338 functions (68.29 %), 621,616 / 1,599,953 bytes (38.85 %)**; game
    **3,668 / 4,908 (74.74 %)**, 486,877 / 1,132,862 bytes (42.98 %); crt 326 / 874
    (47,255 bytes), demonware 1,017 / 1,379 (87,484 bytes), dxerr/vorbis/zlib 0. The
    previously recorded baseline (2,699 / 7,267, 199,099 bytes; game 2,371 / 4,837,
    151,816 bytes) was stale: the tree already held unmeasured matches (especially
    demonware) and `functions.csv` now counts 7,338 functions (game 4,908, was 4,837);
  - existing functions behaviour-tested: **0** new (24 from Batches 2–4 remain
    `behavior tested`);
  - remaining missing game functions (excluding import thunks and protection entry
    points): **0**, 0 recorded bytes (was 21 functions / 4,710 bytes before Batch 5);
  - remaining `NONMATCHING` functions: 1,169 parsed markers (1,241 grep lines): 1,167
    still differ, 2 (`0x4135C0`, `0x48E440`) now match (stale markers);
  - game baseline: see measured totals above.

## Matching toolchain restored — measured byte coverage (2026-12-26 01:15 UTC)

The matching environment blocker is resolved locally:

1. **Compiler and linker.** `tools/matching/toolkit_extract.py` extracts the payload of
   the free Visual C++ Toolkit 2003 installer (`VCToolkitSetup.exe`, 32,952,488 bytes,
   SHA-256 `03aad135c22e953e0928b118705338afdbd08abf8e4039038ef77945504e65fa`): it
   patches a scratch copy (asInvoker manifest, the .NET 1.1 prerequisite call at file
   offset `0x838a` skipped, certificate directory cleared), captures the MSI the wrapper
   unpacks into `%TEMP%\_isXXXX` while it exists, extracts its CAB with `tar` and maps
   cabinet names back to real paths through the MSI File/Directory tables. Result: 182
   files, `cl.exe` 13.10.3052 and `link.exe` 7.10. Verified: all 182 files hash-identical
   to the working tree, `cl` reports "Microsoft (R) 32-bit C/C++ Optimizing Compiler
   Version 13.10.3052 for 80x86". The Toolkit compiler is build 3052, not the 3077 in
   the EXE Rich header; this is the compiler the existing `NONMATCHING` notes refer to
   ("3052 vs 3077"), so functions whose codegen differs stay parked.
2. **Disassembler.** GNU objdump is absent; `tools/matching/objdump_shim.py` (and
   `objdump_shim.bat`) implements the `-D -b binary -m i386 -M intel --adjust-vma=`
   subset with capstone 5.0.7. Output verified identical to the Python shim on a sample.
3. **Reference image.** `tools/matching/unicorn/unpack_image.py` now also emits the IAT
   slot map and a PE reference image with a synthetic `.idata` section
   (`--imports-out`, `--ref-exe`), because the Steam stub overwrote the
   OriginalFirstThunk entries with resolved stub addresses. The real import directory
   is at VA `0x62DAA8` with FirstThunk slots `0x596000`..`0x5962F4` (180 slots, 11
   descriptors); the synthetic table names each slot from the emulation map. `.text`
   bytes are unchanged; image SHA-256 stays `9c44ba7d…4d3b`.

Commands (local, Windows):

```
python tools/matching/unicorn/unpack_image.py --exe OR2006C2C.EXE --out unpacked_image.bin ^
  --sha256 9c44ba7d7bb370bf1b0cbeb5c69c51f9aa147598f589ab1150ce852f6f934d3b ^
  --imports-out import_slots.csv --ref-exe OR2006C2C.ref.exe
python tools/matching/toolkit_extract.py --setup VCToolkitSetup.exe --out vc71
set OR2_EXE=...\OR2006C2C.ref.exe
set OR2_VC71=...\vc71
set OBJDUMP=...\tools\matching\objdump_shim.bat
python tools/matching/mtool.py build
python tools/matching/mtool.py diff
python tools/matching/mtool.py report
```

Measured result (`tools/matching/data/PROGRESS.md`): **5,011 / 7,338 functions
(68.29 %), 621,616 / 1,599,953 bytes (38.85 %)** overall; game **3,668 / 4,908
(74.74 %)**, 486,877 / 1,132,862 bytes (42.98 %). `mtool.py diff` compared 6,003 mapped
functions: 4,671 MATCH / 1,332 DIFF (1,507 unmapped symbols learned from the EXE; 4,656
`ok` results plus 355 auto-matched lib/import-thunk entries in the report). Coverage
of matched functions was spot-checked: trailing jump tables are covered by the
relocation checks in `compare()`.

Of the 162 DIFF functions without a `NONMATCHING` marker, 20 are the WIP
reconstructions from Batches 5–8 (`FUN_42a0a0`, the 4 ghost functions, the 9 PMT
loader functions, the 5 stream-job helpers; scores 0.043–0.800 under 3052); the rest
are e.g. `0x57A960`/`0x579880` mp_int helpers and other parked attempts. `FUN_4b0780`
(5 bytes) and the `FUN_438d10` adjustor thunk are the only Batch 5–8 items already
matching. `FUN_438d10` is compiler-generated by the `C_4380a0` class and is not in
`results.json` because the build's adjustor thunk name is not in the symbol map.

Changed paths: `tools/matching/toolkit_extract.py` (new),
`tools/matching/objdump_shim.py` + `tools/matching/objdump_shim.bat` (new),
`tools/matching/unicorn/unpack_image.py`, `tools/matching/data/PROGRESS.md`,
`docs/decomp/{PROGRESS.md,HANDOFF.md}`.

## Batch 8 — image draw and final thunks reconstructed

`tools/matching/data/src/m4/sprite_image.cpp` (new) reconstructs the 2D image draw
`0x42A0A0`; the two remaining 5/8-byte thunks are reconstructed in
`tools/matching/data/src/game/getters.cpp` (`FUN_4b0780`) and generated by the
multiple-inheritance class in `tools/matching/data/src/m4/m6_task_objs.cpp`
(`FUN_438d10`). This closes the missing-game-function list (0 functions / 0 bytes
remaining). `tools/matching/unicorn/compare_sprite_image.py` runs the original PC
bytes in Unicorn and the reconstructed C++ (compiled with MSVC 14.44, x86) through
19 deterministic scenarios (79 compared output lines): 0 mismatches.

| PC VA | Size | Routine | Behaviour recovered | Status |
| --- | --- | --- | --- | --- |
| `0x0042A0A0` | 527 | `FUN_42a0a0` | Image draw through the global ID3DXSprite `g_95b218`: returns when the sprite is null; uses the direct texture at `+0x38` or resolves token `+0x00` (`bank = token >> 16`, `index = token & 0xffff`) via `g_956d88[bank]` (bank `< 0x4b`, state 2, non-null handle); `GetLevelDesc(0, &desc)` (vtable `+0x44`); defaults rect to the texture size when `(left,right)` or `(top,bottom)` are zero; builds bottom-up rect `{left, H-bottom, right, H-top}`, crops one texel from the right when `right-left > 2`; `e = flags ^ 2` mirrors X (`e&1`: negate scaleX, `tx = rw*scaleX + tx`) and Y (`e&2`: negate scaleY, `ty += rh*scaleY`); centre from record, zero (`flags&4`, `0x619a34`), or half extent (`flags&8`, `0x628064`); `tx = x - cx*scaleX`, `ty = y - cy*scaleY`; scale/translation multiplied by screen scale globals `0x740c94`/`0x740c98`; `D3DXMatrixTransformation2D` (thunk `0x439400`, IAT `0x596294`) with no scaling/rotation centre and zero scaling rotation; `SetTransform` (vtable `+0x14`) and `Draw(tex, rect, 0, 0, color)` (vtable `+0x24`). Record passed in ESI (live-in LTCG register argument). | behavior tested (not byte matched) |
| `0x00438D10` | 8 | `FUN_438d10` | Adjustor thunk `sub ecx, 0x14; jmp 0x4380D0` in the secondary `Base_4380a0` vtable at `0x627FD8`: converts a `Base_4380a0*` (second base at `+0x14` of `C_4380a0`) to the complete object and tail-jumps to the scalar deleting destructor `??_GC_4380a0` (`0x4380D0`). Generated by the existing `struct C_4380a0 : B_48f910, Base_4380a0` in `m6_task_objs.cpp`; compiling that class with MSVC 14.44 emits the identical `sub ecx, 0x14; jmp` thunk (adjustor{20}; newer toolchains put the vector deleting destructor slot there, VC 7.1 the scalar slot). | behavior tested (not byte matched) |
| `0x004B0780` | 5 | `FUN_4b0780` | Forwarding table entry (`0x59C110`) tail-calling the game-state update `0x4B0590`: `jmp 0x4B0590`. Compiles to a 5-byte `jmp` with MSVC 14.44. | behavior tested (not byte matched) |

Evidence: `tools/matching/unicorn/compare_sprite_image.py` +
`sprite_image_runner.cpp` (see
[`tools/matching/unicorn/README.md`](../../tools/matching/unicorn/README.md)).
Local result: `sprite image: 79 lines, 0 mismatches (19 scenarios)`; a mutation
of the right-edge crop boundary (`> 2` to `>= 2`) fails the comparison at the
`width == 2` scenario. `sprite_image.cpp` and `getters.cpp` compile cleanly with
MSVC 14.44 (`cl /c /O2 /Ob1 /Gy /arch:SSE`). The `GetLevelDesc` vtable call uses
the same `Texture_42a0a0` interface as `texture_size.cpp` (this on the stack,
stdcall, 3 arguments, `D3DSURFACE_DESC` at `+0x18`/`+0x1c`); the IAT slot
`0x596294` was confirmed as `D3DXMatrixTransformation2D` by the stub emulation
(`0x439400` = `jmp [0x596294]`).

## Batch 7 — stream-thread job helpers reconstructed

`tools/matching/data/src/m4/stream_jobs.cpp` (new) reconstructs five PC functions
around the stream-thread job queues and node pools. `tools/matching/unicorn/compare_stream_jobs.py`
runs the original PC bytes in Unicorn and the reconstructed C++ (compiled with MSVC
14.44, x86) through 37 deterministic scenarios (186 compared output lines): 0
mismatches.

| PC VA | Size | Routine | Behaviour recovered | Status |
| --- | --- | --- | --- | --- |
| `0x00423400` | 158 | `FUN_423400` | File-cache slot reservation: scans the `g_955aa0` slots at `g_955a98` (0x10 each) for `(key, subkey)`; a hit stores the index, increments `users` (+0xc) and returns 1; otherwise takes the next free slot from cursor `g_955a9c` (wrapping at count), stores keys, `users++`, advances/wraps the cursor and returns 0. Key in EBX, subkey in EDI, out pointer on the stack. | behavior tested (not byte matched) |
| `0x00423F90` | 248 | `FUN_423f90` | Read request cancel (`id` in ESI): returns immediately for `0x80000000`; otherwise locks queue A (`g_955aac`/`g_955aa4`), finds the node whose job id (+0xc) matches, sets job+0x10 = 1 and calls the object's cancel callback (job+0x14 → object, object+0x2c → ops, ops+0x14, object pushed), releases the semaphore; repeats for queue B (`g_955a90`/`g_955a88`); resumes the worker thread `g_955a5c`. | behavior tested (not byte matched) |
| `0x00424430` | 182 | `FUN_424430` | Pool init (pool in EBX, count in EAX, stride in EDI, createSem on stack): allocates `count*(stride+0xc)` through `g_753d2c`, puts element data at the front and `count` 12-byte nodes (data ptr, next, prev) after `count*stride`, links them both ways with null ends, sets head/tail; count 0 clears head/tail/alloc; optionally creates a count-1 semaphore; returns the allocation base. | behavior tested (not byte matched) |
| `0x004244F0` | 135 | `FUN_4244f0` | Pool alloc (pool in EAX): with a semaphore waits forever and returns 0 on wait failure; takes the head node, clears head/tail when it was the only node or makes the next node's prev null, clears the node's next, releases the semaphore and returns the node. | behavior tested (not byte matched) |
| `0x00424580` | 122 | `FUN_424580` | Pool free (pool in EAX, node in ESI): with a semaphore waits forever and returns on wait failure; appends the node at the tail (empty pool sets head/tail), links old tail next / node prev, clears node next and prev when empty, releases the semaphore. | behavior tested (not byte matched) |

Evidence: `tools/matching/unicorn/compare_stream_jobs.py` + `stream_jobs_runner.cpp`
(see [`tools/matching/unicorn/README.md`](../../tools/matching/unicorn/README.md)).
Local result: `stream jobs: 186 lines, 0 mismatches (5 functions)`. The matching
source also compiles cleanly with MSVC 14.44 (`cl /c /O2 /Ob1 /Gy /arch:SSE`).
Import slots resolved from the stub emulation: `0x596114` `WaitForSingleObject`,
`0x596118` `CreateSemaphoreA`, `0x59611c` `ReleaseSemaphore`, `0x596120`
`SuspendThread`, `0x596124` `ResumeThread`. `0x424430`, `0x4244F0` and `0x424580`
contain 16-byte protection junk blocks (`eb 0e "Ma0WyG1km" <id>`) inside their
recorded ranges.

## Batch 6 — PMT bank loader reconstructed (course loading)

`tools/matching/data/src/game/pmt_loader.cpp` (new) reconstructs nine PC functions
of the PMT bank loader (object/texture bank load and release, streamed bank load
state machine). `tools/matching/unicorn/compare_pmt_loader.py` runs the original PC
bytes in Unicorn and the reconstructed C++ (compiled with MSVC 14.44, x86) through
8 deterministic scenarios (249 compared output lines): 0 mismatches.

| PC VA | Size | Routine | Behaviour recovered | Status |
| --- | --- | --- | --- | --- |
| `0x0042E490` | 82 | `FUN_42e490` | Start object load: `base = *bank->system_ref`; `bank->system = base`; `bank->object_table = base+0x14` with `*(base+0x14) = base+0x18`; `object_count = *(base+4)`; `g_95b230 = 0`; `g_95b234 = 0x18`; `bank->texture_table = 0`. | behavior tested (not byte matched) |
| `0x0042E4F0` | 849 | `FUN_42e4f0` | One object per call: relocate 13 object pointers by system base; for each group (0x2c bytes) and frame create vertex/index buffers (Lock/Unlock, source bytes from video), call `40FD70(rec, material, group)` per material (0x18-byte records, 0x58-byte materials), advance `g_95b230`/`g_95b234`; returns 1 at end. | behavior tested (not byte matched) |
| `0x0042E850` | 97 | `FUN_42e850` | Start texture load: handle table at `base + g_95b234`, first word points to handles; advance cursor by `count*4 + 4`; `texture_records = base + offset + 0xc`; `g_957be0 = records`; `g_95b22c = 0`. | behavior tested (not byte matched) |
| `0x0042E8C0` | 253 | `FUN_42e8c0` | One texture per call: 0x14-byte record, source offset `+4`, format `+0xd`, size `+0x10 + 0x80`; cube path when `*(video+source+0x70) != 0` (`D3DXCreateCubeTextureFromFileInMemoryEx`, -1/-1, filters 1/1), else `D3DXCreateTextureFromFileInMemoryEx` (mips 4, filter 1, mip filter 3); failures store 0; advance record +0x14 and index; returns 1 at end. | behavior tested (not byte matched) |
| `0x0042E9C0` | 254 | `FUN_42e9c0` | Release vertex/index buffers for `count` objects from the object table (vertex slots `g*16+f*4`, index slots `g*4`), clearing handles; clears `bank->object_table`. | behavior tested (not byte matched) |
| `0x0042EAC0` | 108 | `FUN_42eac0` | Release `count` texture handles from the texture table, skipping null and the `g_8a89f4` sentinel; clears `bank->texture_table`. | behavior tested (not byte matched) |
| `0x0042FE20` | 617 | `FUN_42fe20` | Streamed bank load step for `g_956d88[index]`: `440D50(kind in {4,5,7,9})`, `ResumeThread(g_955a5c)`, state 1 open (`4239C0(name, "cx")`) + 8-byte header read (`423CF0`), state 2 wait (`423E30`) then allocate `g_95a540+8` with trailer, `411940`, system block + data reads, state 3/4 wait then `430090` + `423BD0` + state 5, state 5 `430120` then status 2/state 3/`411A50` clear; `440D70`/`440D90(0)` epilogue. | behavior tested (not byte matched) |
| `0x00430090` | 144 | `FUN_430090` | Relocate loaded system block: block `+14`/`+1c` and entry table `+14` entries `+4` by block base; `slot->table = g_95a540 - count*4 + block`; `slot->records = block + *(block+4) + 0xc`; `g_95a548 = records`; `g_95b25c = 0`. | behavior tested (not byte matched) |
| `0x00430120` | 209 | `FUN_430120` | One texture of loaded block per call: entry `[slot+4]+8` count, record at `g_95a548`, format byte `+0xd` and size `+0x10` gate, `D3DXCreateTextureFromFileInMemory` into `slot->table + g_95b25c*4`, failure logs `536D82(hr)` via `4021B0`; advances `g_95a548` by 0x14 and `g_95b25c`; returns 1 at end. Takes the slot in ESI (live-in from `42FE20`). | behavior tested (not byte matched) |

Evidence: `tools/matching/unicorn/compare_pmt_loader.py` + `pmt_loader_runner.cpp`
(see [`tools/matching/unicorn/README.md`](../../tools/matching/unicorn/README.md)).
Local result: `pmt loader: 249 lines, 0 mismatches (8 scenarios)`. The matching
source also compiles cleanly with MSVC 14.44 (`cl /c /O2 /Ob1 /Gy /arch:SSE`).
`0x536D82` is `__stdcall` (one stack argument, `ret 4`); `40FD70` is called with
LTCG register arguments (record in EAX, material in ECX, group in EDX).

## Batch 5 — ghost record functions reconstructed (race flow)

`tools/matching/data/src/game/ghost_record.cpp` (new) reconstructs four PC functions
that had no body in the matching tree. `tools/matching/unicorn/compare_ghost_record.py`
runs the original PC bytes in Unicorn and the reconstructed C++ (compiled with MSVC
14.44, x86) through 16 deterministic scenarios (34 compared output lines): 0 mismatches.

| PC VA | Size | Routine | Behaviour recovered | Status |
| --- | --- | --- | --- | --- |
| `0x004664B0` | 300 | `FUN_4664b0` | if `count` and `4505D0() > 600`: copy name from `0x830C10` to record `+0x104`, magic `"NHOT"`, car byte from AX (negative → `450320()`), `time = 451180(1)`, 15×4 lap table via `450610`, `count = [0x7F8EF4]`, `size = 4662F0(record)`, `malloc(0x9E00)`, zero, copy `0x9CAC`, CRC with `+0xFC = 0xFFFF` via `449A80(buf, size)` into `+0xFC` and `[0x7F9228]+0xFC`, free. | behavior tested (not byte matched) |
| `0x004665E0` | 186 | `FUN_4665e0` | same record update without the `count`/`4505D0` gate, the time and the lap table. | behavior tested (not byte matched) |
| `0x00466DD0` | 126 | `FUN_466dd0` | if `[0x7F92B8]`: when `[0x7F9224]` has `"NHOT"` at `+0x13958` and `465EC0()`, copy `0x272B` dwords to `[0x7F9228]`, `4665E0(48B320())`, `[0x7F92C4] = 0`; returns AL=1 unless tag missing. | behavior tested (not byte matched) |
| `0x00467A50` | 100 | `FUN_467a50` | if `[0x7F92B8] == 0`: if `4962A0()` clears `[0x7F92C4]`; else when `465EC0()`: `4675F0(48B320(), 0x830C10)`, `4664B0(48B320())`, `[0x7F92C4] = 0`; returns AL=1. | behavior tested (not byte matched) |

Evidence: `tools/matching/unicorn/compare_ghost_record.py` +
`ghost_record_runner.cpp` + `ghost_name_hook.h` (see
[`tools/matching/unicorn/README.md`](../../tools/matching/unicorn/README.md)).
Local result: `ghost record: 34 lines, 0 mismatches (16 scenarios)`. The matching
source also compiles cleanly with MSVC 14.44 (`cl /c /O2 /Ob1 /Gy /arch:SSE`).

## Matching toolchain blocker (reported 2026-12-26; resolved 01:15 UTC — see section above)

Items 1–4 below are resolved locally by the Toolkit 2003 extraction, the capstone
objdump shim and the synthetic import directory; item 5 (protection junk blocks) and the
3052-vs-3077 compiler-build difference remain. Original report:

Byte matching was blocked by the environment, not by the sources:

1. **No Visual C++ 13.10.3077 compiler.** Only MSVC 14.44.35207 (VS 2022
   BuildTools, x86/x64) is installed. The legitimate free Visual C++ Toolkit 2003
   installer (`VCToolkitSetup.exe`, 32,952,488 bytes, SHA-256
   `03aad135c22e953e0928b118705338afdbd08abf8e4039038ef77945504e65fa`) was obtained
   from the archive.org mirror, but (a) the toolkit compiler is 13.10.3052, not
   13.10.3077, and (b) the installer requires elevation (WinError 740); after
   patching its embedded manifest to `asInvoker` it starts but exits 1645 because
   its .NET Framework 1.1 prerequisite cannot run on this Windows 11 machine
   without elevation. No compiler was installed.
2. **No GNU `objdump`.** `mtool.py` disassembles through `objdump` (default
   `C:\devkitPro\msys2\usr\bin\objdump.exe`); devkitPro/msys64/LLVM are absent.
   Python `capstone` 5.0.7 is available if a fallback disassembler is added.
3. **No `work/matching/config.json`** and no `work/` directory; the pipeline has
   never been run in this checkout.
4. **Reference image mismatch.** `functions.csv` / the restored PE image is
   `0x58F400` bytes, SHA-256 `8e564ef6425f4048c4d5a0c065632064b2b44e4072391ef99d9bc79774c27b51`;
   the pinned image in `tools/run_pc_oracle.py` is `5,828,096` bytes, SHA-256
   `7c4e8ec6fcc54e04bfd82e6165e789dfe462e898dcde6f1107d7cc72799fa93d`; the Unicorn
   oracle uses the `0x590000`-byte image `9c44ba7d…4d3b`. The hash difference must
   be resolved before any match result can be trusted.
5. **Protection junk blocks.** The unpacked image contains 86 occurrences of
   `eb 0e 4d 61 30 57 79 47 31 6b 6d <id>` (`jmp +0x0e` over the 14-byte marker
   `"Ma0WyG1km"` + dword id) inside 43 function ranges (e.g. `0x466dd0`,
   `0x467a50`, `0x423670`, `0x42ebf0`). Compiler output cannot contain these
   bytes, so those functions cannot match their full recorded ranges without a
   documented normalisation step.

## Batch 3 — collision response verification

`tools/matching/unicorn/collision_oracle.py`, `collision_runner.cpp` and
`compare_collision.py` compare seven collision-response routines against the original PC
bytes (1,580 deterministic cases, 0 mismatches, exit code 1 on any mismatch):

| Routine | PC address | Cases | Result |
| --- | --- | --- | --- |
| `set_collision_timer` | `0x004A47F0` | 120 | 0 mismatches |
| `calc_rebound_heading` | `0x00503380` | 160 | 0 mismatches |
| `calc_rebound_heading_float` | `0x005033F0` | 300 | 0 mismatches |
| `pc_direction_xz` | `0x00487790` | 400 | 0 mismatches |
| `contact_matrix` | `0x004A63C0` | 200 | 0 mismatches |
| `maximum_velocity_check` | `0x004A65C0` | 200 | 0 mismatches |
| `calc_wall_impact_angle` | `0x005034C0` | 200 | 0 mismatches |

All seven were already implemented in `pc_wall_response.cpp`, `pc_wall_rebound.hpp`,
`pc_contact.cpp` and `pc_crash.cpp` and already had behaviour/golden tests
(`test_wall_response.cpp`, `test_wall_rebound.cpp`, `test_contact.cpp`,
`test_crash*.cpp`). No production code changed; no discrepancy found. The oracle adds an
x87 model of the `D3DXVec3Normalize` thunk (`0x4393E8`). `calc_wall_impact_angle` keeps
`|dot| < 0.999` because the PC CRT `acos` error path enters the matherr machinery, which the
oracle does not map.

## Batch 4 — wall response chain verification

`compare_wall_response.py` (same oracle and native runner, shared 0x4000-byte context
buffer) compares thirteen further wall-response routines: 2,000 deterministic cases,
0 mismatches:

| Routine | PC address | Cases | Result |
| --- | --- | --- | --- |
| `pc_find_stage_record` | `0x0044C8D0` | 100 | 0 mismatches |
| `pc_stage_number` | `0x0044DC50` | 100 | 0 mismatches |
| `pc_stage_property` | `0x0044C940` | 100 | 0 mismatches |
| `check_crush_entrapment_length` | `0x005036C0` | 150 | 0 mismatches |
| `check_friction_entrapment_length` | `0x00503720` | 150 | 0 mismatches |
| `pc_pack_route` | `0x004503D0` | 100 | 0 mismatches |
| `pc_unpack_route` | `0x00450490` | 100 | 0 mismatches |
| `pc_save_route_progress` | `0x00456820` | 150 | 0 mismatches |
| `pc_set_route_choice` | `0x00451140` | 200 | 0 mismatches |
| `pc_get_route_choice` | `0x00451350` | 250 | 0 mismatches |
| `pc_enqueue_sound` | `0x00424940` | 150 | 0 mismatches |
| `calc_friction_status` | `0x00503BF0` | 200 | 0 mismatches |
| `cw_rebound_status` | `0x00503A20` | 250 | 0 mismatches |

All were already implemented in `pc_wall_response.cpp` / `pc_wall_rebound.hpp` with golden
corpora tests (`test_wall_response_golden.cpp`, `test_wall_rebound_golden.cpp`, corpora not
committed). No production code changed; no discrepancy found. Two oracle-setup issues were
found and fixed while building the harness (sound write cursor is the separate global
`0x956124`, and the rotation constants live at `0x5E302C`/`0x5E3030`).

## Batch 2 verification harness — published

The Batch 2 Unicorn harness is now committed under
[`tools/matching/unicorn/`](../../tools/matching/unicorn/README.md):

- `unpack_image.py` — rebuilds the `0x590000`-byte memory image from the retail
  `OR2006C2C.EXE` (SHA-256 `4876712f…fec1`) and checks it against
  `9c44ba7d…4d3b`; verified locally.
- `pc_oracle.py` — Unicorn oracle (image base `0x400000`, x87 CW `0x007F`, D3DX hooks).
- `drift_runner.cpp` — native runner built with MSVC 14.44; README has the exact `cl` line.
- `compare_drift.py` — 1,440 deterministic cases (curve 300 / seed 7, `RearGripCtrl` 400 /
  seed 8, `SlipAngleCtrl` 580 / seed 1, `CorneringCtrl` 160 / seed 5); exit code 1 on any
  mismatch. Verified locally: `total: 1440 cases, 0 mismatches`.
- `gen_drift_vectors.py` — regenerates the expectation tables in
  `tools/tests/test_drift_transitions.cpp`; output verified identical to the committed
  vectors.

**Batch 1 (road friction) oracle result is independently unverified**: no separate
verification script from Batch 1 was preserved. It remains tracked only by
`tools/tests/test_wheel_dynamics.cpp` (behavior tested, not byte matched).

## Batch 1 — road friction input to tire grip

**Scope.** `HANDOFF.md` steps 2–4: trace the road friction input to tire grip, check whether
another component already implements it, verify against the PC Steam `OR2006C2C.EXE` using the
Lindbergh `DrivingControl` / `GetRoadMu` / `CalcTireGrip` symbols as leads, and add a focused
regression test with PC-derived expected values (normal, low grip, boundary).

**Reference builds.**

- PC: `OR2006C2C.EXE` (Steam build, image base `0x400000`). The retail file is Steam-packed
  (`962,560` bytes, SHA-256 `4876712f501640951d892069db826e431aede3e4ab87686fc1d556e26df9fec1`).
  Steamless 3.x rejected it (entry `0x401000` is `mov eax, 0x98F8BC; jmp eax`; the stub lives in
  `.rsrc`, not a `.bind` section). The image was restored instead by emulating the stub
  (aPLib stage-1 at `0x98F7EC`, stage-2 loader at `0x98EA68`, then `SteamStartup`). The restored
  image contains all 7,344 functions of `functions.csv`; reconstructed file `0x58F400` bytes,
  SHA-256 `8e564ef6425f4048c4d5a0c065632064b2b44e4072391ef99d9bc79774c27b51`.
- Lindbergh: `C:\idb\outrun2\Jennifer\Jennifer` (32-bit x86 ELF, unstripped `.symtab`).
  Symbols used: `DrivingControl 0x08066F8C`, `GetRoadMu 0x08067DF0`, `CalcTireGrip 0x08067E94`,
  `assMuControl 0x0806480E`, `assInduceSpin 0x08064734`.

**Findings.** The road friction input is already implemented natively:
`get_road_mu` / `ass_mu_control` in `pc_wheel_dynamics.cpp` (`pc_road_mu.hpp`), consumed by
`tire_grip` in `pc_driving.cpp`, and wired into `driving_control` in `pc_driving_control.cpp`.
Disassembly of the PC bytes confirms the fallback table (`1 -> 0.0`; `4/8/16/0x8000 -> 0.7`
at `0x005C403C`; everything else `1.0` at `0x0062806C`), the service-gated lookup
(`0x0055A930`, `0x0046C450(road_id=[event+0xD38], surface)`), the four `assMuControl`
propagation rules, the `tire_grip` coefficient formula and flags (`event+0x283` disable,
`event[4] & 0x100000` load select), and the full `DrivingControl` call order. Details and
Lindbergh/PC differences are in [FUNCTION_MAP.md](FUNCTION_MAP.md). No production code was
changed; the live path was left as is.

**Changed paths.**

- `tools/tests/test_wheel_dynamics.cpp` — extended `check_road_grip` (all PC switch-tree
  surface values, exact fallback constant bits, `assMuControl` propagation rules) and added
  `check_tire_grip_pc_values` (normal 3000, low Mu 0.25 -> 750, coefficient upper/zero/lower
  clamp boundaries, load-select flag, front/rear axle parameter split, disable flag).
- `docs/decomp/FUNCTION_MAP.md`, `docs/decomp/PROGRESS.md`, `docs/decomp/HANDOFF.md`.

**Tests run (local, Windows).**

| Check | Result |
| --- | --- |
| `test_wheel_dynamics` compiled with MSVC 14.44 (x64, `/std:c++20 /O2 /MD`) against `pc_driving.cpp`, `pc_wheel_dynamics.cpp`, `pc_x87.cpp`, `pc_x87_golden.cpp` and run | passed: `wheel dynamics: 139422 checks passed; 4096 synthetic retained known-tail steps, not a recorded race` |

**Skipped checks and why.**

- `premake5 gmake2`, `build/host/bin/Debug/control-tests`, `tools/suite.py` (`wheel_dynamics`,
  `steering_resistance`, `suspension_tire_load`) — require Linux with Premake 5 beta 2; not
  available on this machine. The single test binary above was built directly with MSVC instead.
- `tools/run_pc_oracle.py` — Linux x86-64 only, and it hash-pins the unpacked Steam build
  (`5,828,096` bytes, SHA-256 `7c4e8ec6fcc54e04bfd82e6165e789dfe462e898dcde6f1107d7cc72799fa93d`);
  the reconstructed image here is `5,829,632` bytes, SHA-256 `8e564ef6…` (size differs by `0x400`,
  content differs). The pin was not modified. No Batch 1 road-friction Unicorn script was
  preserved, so the Batch 1 oracle result is **independently unverified** (behaviour test only).
- `tools/matching/mtool.py diff` / byte match — needs Windows Python plus the VC7.1 toolchain
  (`OR2_VC71`) and `OBJDUMP`; not available here. Statuses therefore stay `behavior tested`
  (or `candidate`), never `byte matched`.
- `git diff --check` — run before commit.

**Remaining gaps / uncertainties.**

- Byte match for `GetRoadMu`, `assMuControl`, `tire_grip`, `induce_spin`, `DrivingControl`,
  `brake_pressure` is not attempted.
- `induce_spin` (`0x00518360`) and `DrivingControl` (`0x00502C90`) were compared structurally
  only (entry/timer path and call order); they remain `candidate`.
- The exact reference unpacked build hash used by the oracle is still unmatched; obtaining that
  file (or updating the pin) is a maintainer decision.
- `tire_grip` NaN clamp semantics differ between PC (`COMISS`/`JBE`, keeps NaN) and Lindbergh
  (`MAXSS`/`CMPNLTSS`, yields 0); native code follows the PC form. Not exercised by a test.

**Next task.** Batch 2 per `HANDOFF.md` step 5: drift transitions.

## Batch 2 — drift transitions

**Scope.** `HANDOFF.md` step 5 (first part): verify the drift-transition routines
`RearGripCtrl` (`0x004A2FA0`), the rear-grip curve helper (`0x004A3260`), `SlipAngleCtrl`
(`0x004A3310`) and `CorneringCtrl` (`0x004A3950`) against the PC Steam build, using the
Lindbergh symbols `RearGripCtrl 0x08062554`, `SlipAngleCtrl 0x0806289C`,
`CorneringCtrl 0x080630FA` as leads, and add PC-derived regression tests.

**Reference builds.** Same PC restored memory image and Lindbergh ELF as Batch 1.

**Findings.** All four routines were already implemented in
`src/client/game/driving/pc_common_control.cpp` / `.hpp`. The PC disassembly matches the
implementations instruction-for-instruction in constants and control flow, including the
stale-flag `JNS` after `CVTTSS2SI` in `SlipAngleCtrl` (the `d` sign branch is decided by the
old angle sign, not `d`), the `params+0x205C` maximum-delta value being a float, the
`|sin(d46)|` blend in the curve helper, and the matrix push/rotate/multiply/project/pop
sequence in `CorneringCtrl`. To verify beyond hand-derived values, the original PC function
bytes were executed under Unicorn against synthetic buffers (platform calls stubbed) and
compared byte-for-byte with the native functions:

| Function | Oracle cases | Result |
| --- | --- | --- |
| `rear_grip_curve_4a3260` | 300 | 0 mismatches (bit-identical) |
| `rear_grip_ctrl` | 400 | 0 mismatches (bit-identical) |
| `slip_angle_ctrl` | 580 | 0 mismatches (bit-identical, incl. assist path) |
| `cornering_ctrl` | 160 | 0 mismatches (bit-identical, incl. pushed matrix slot) |

The oracle required setting the x87 control word to `0x007F` (24-bit precision) to match
the game's FPU mode; without it the curve helper differed by 1 ulp. No production code was
changed.

**Changed paths.**

- `tools/tests/test_drift_transitions.cpp` (new) — PC-derived vectors for the four routines:
  `check_rear_grip_curve` (10 cases + negative index rejection), `check_rear_grip_ctrl`
  (22 cases: timer, volume edges, manual counters, assist spans, work bit 3, side override,
  clamps), `check_slip_angle_ctrl` (23 cases: speed clamps, timer table switch, `d4A`
  branches, opposite-steer `d3C` blend, disable reset, assist gate/state/clamp, work dot,
  max-delta and `±0x3400` saturation), `check_cornering_ctrl` (12 cases: guard bounds,
  `A==B` path, general paths, stack restoration, pushed-matrix result).
- `tools/premake/targets.json`, `tools/premake/cases.json` — registered
  `test_drift_transitions` and the `drift_transitions` case.
- `docs/decomp/FUNCTION_MAP.md`, `docs/decomp/PROGRESS.md`, `docs/decomp/HANDOFF.md`.

**Tests run (local, Windows).**

| Check | Result |
| --- | --- |
| `test_drift_transitions.cpp` compiled with MSVC 14.44 (x64, `/std:c++20 /O2 /MD`) against `pc_common_control.obj` and the driving objects, `exe_image` stubbed locally, and run | passed: `drift transitions: 403 checks passed` |
| Unicorn oracle comparison (`tools/matching/unicorn/compare_drift.py`, committed) | 0 mismatches over 1440 synthetic cases across the four routines |

**Skipped checks and why.**

- Linux Premake suite / `tools/suite.py` / `control-tests` — same environment limitation as
  Batch 1 (no Linux/Premake locally).
- `tools/run_pc_oracle.py` and `tools/matching/mtool.py` byte match — same as Batch 1; the
  committed `tools/matching/unicorn/` harness is a behaviour oracle, not the repo byte matcher.
- Lindbergh body comparison for these four routines — only the `.symtab` names/addresses
  were used; no Lindbergh disassembly comparison was done in this batch.

**Remaining gaps / uncertainties.**

- No function is byte matched; statuses stay `behavior tested`.
- Lindbergh/PC body differences for these routines are not yet catalogued (symbol addresses
  only).
- The oracle harness is now committed under `tools/matching/unicorn/`; only the native
  runner binary is local (built from `drift_runner.cpp`).
- `test_drift_transitions` was built with MSVC directly, not through Premake.

**Next task.** Batch 3 per `HANDOFF.md` step 5: collision response.
