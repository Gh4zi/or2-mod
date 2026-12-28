# Unicorn PC oracle harness

Runs the original Steam-build function bytes under Unicorn and compares the
result with the native C++ implementations on identical synthetic inputs.
This is a **behaviour oracle**, not the `mtool.py` byte-match pipeline: it does
not establish a `byte matched` status in `FUNCTION_MAP.md`.

## Inputs and hashes

| File | Size | SHA-256 |
| --- | --- | --- |
| Retail `OR2006C2C.EXE` (Steam-packed, not committed) | 962,560 | `4876712f501640951d892069db826e431aede3e4ab87686fc1d556e26df9fec1` |
| Reconstructed memory image `unpacked_image.bin` (not committed) | 5,832,704 (`0x590000`) | `9c44ba7d7bb370bf1b0cbeb5c69c51f9aa147598f589ab1150ce852f6f934d3b` |

`unpack_image.py` maps the PE, emulates the Steam stub (aPLib stage-1 at
`0x98F7EC`, stage-2 loader at `0x98EA68`, then `SteamStartup`) with Unicorn and
writes the in-memory image. Steamless 3.x does not recognise this stub.

Address convention: **VA = RVA + 0x400000**, matching
`tools/matching/data/functions.csv`. The image is loaded at `0x400000`.

The game creates its Direct3D 9 device without `D3DCREATE_FPU_PRESERVE`, so the
x87 control word is `0x007F` (24-bit precision, exceptions masked). The oracle
installs this through `fldcw`; without it the rear-grip curve helper differs by
1 ulp on some inputs.

## Dependencies

- Python 3.13.12
- `unicorn` 2.1.4
- `pefile` 2024.8.26 (only for `unpack_image.py`)
- MSVC 14.44.36202 (x64, `/std:c++20 /O2 /MD`) or another C++20 compiler for
  the native runner

## Commands

Run from the repository root; `<exe>` is the local retail EXE path.

```sh
# 1. Reconstruct the memory image (writes ~5.8 MB of game code; do not commit).
python tools/matching/unicorn/unpack_image.py --exe "<exe>" --out unpacked_image.bin \
  --sha256 9c44ba7d7bb370bf1b0cbeb5c69c51f9aa147598f589ab1150ce852f6f934d3b

# 2. Build the native runner (from a VS2022 x64 developer prompt).
cl /nologo /std:c++20 /EHsc /O2 /MD /W3 /D_CRT_SECURE_NO_WARNINGS ^
  /I src\client\game /I src\common /I src\client\component /I src\client\loader ^
  tools\matching\unicorn\drift_runner.cpp ^
  src\client\game\driving\pc_common_control.cpp src\client\game\driving\pc_x87.cpp ^
  src\client\game\driving\pc_x87_golden.cpp src\client\game\driving\pc_driving.cpp ^
  src\client\game\driving\pc_wheel_dynamics.cpp src\client\game\driving\pc_matrix_stack.cpp ^
  src\client\game\driving\pc_chassis.cpp src\client\game\driving\pc_wrecker.cpp ^
  src\client\game\driving\pc_wall_response.cpp src\client\game\driving\pc_wall_geometry.cpp ^
  src\client\game\driving\pc_collision.cpp src\client\game\driving\pc_crash.cpp ^
  src\client\game\driving\pc_ground_collision.cpp src\client\game\driving\pc_course_spline.cpp ^
  src\client\game\driving\pc_course_topology.cpp src\client\game\driving\pc_course_query.cpp ^
  src\client\game\driving\pc_course_world.cpp src\client\game\driving\pc_course_environment.cpp ^
  src\client\game\driving\pc_coli_car.cpp src\client\game\driving\pc_contact.cpp ^
  src\client\game\driving\pc_steering.cpp src\client\game\driving\pc_tire_geometry.cpp ^
  src\client\game\driving\pc_transmission.cpp src\client\game\driving\pc_driving_control.cpp ^
  src\client\game\driving\pc_suspension.cpp src\client\game\driving\pc_car_services.cpp ^
  src\client\game\driving\pc_car_services_ghost.cpp src\client\game\driving\pc_car_services_net.cpp ^
  src\client\game\driving\pc_environment_blend.cpp src\client\game\driving\pc_camera.cpp ^
  src\client\game\driving\pc_d3dx.cpp /Fe:drift_runner.exe

# 3. Compare 1,440 deterministic cases (exit code 0 only on zero mismatches).
python tools/matching/unicorn/compare_drift.py \
  --image unpacked_image.bin --runner drift_runner.exe

# 4. Regenerate the C++ expectation tables committed in
#    tools/tests/test_drift_transitions.cpp.
python tools/matching/unicorn/gen_drift_vectors.py --image unpacked_image.bin
```

`compare_drift.py` and `gen_drift_vectors.py` verify the image SHA-256 by
default; pass `--skip-hash-check` for a different build.

## Cases, seeds and expected output

`compare_drift.py` uses one fixed `random.Random(seed)` per routine:

| Routine | PC address | Cases | Seed | Expected output |
| --- | --- | --- | --- | --- |
| `rear_grip_curve_4a3260` | `0x004A3260` | 300 | 7 | `curve: 300 cases, 0 mismatches` |
| `rear_grip_ctrl` | `0x004A2FA0` | 400 | 8 | `rgc: 400 cases, 0 mismatches` |
| `slip_angle_ctrl` | `0x004A3310` | 580 | 1 | `slip: 580 cases, 0 mismatches` |
| `cornering_ctrl` | `0x004A3950` | 160 | 5 | `corner: 160 cases, 0 mismatches` |
| **Total** | | **1440** | | `total: 1440 cases, 0 mismatches` |

The comparison is byte-for-byte on the observable outputs:

- `curve`: 32-bit float bits returned in XMM0.
- `rgc`: event bytes `0x10..0x18` and `0xD36..0xDA0`.
- `slip`: event `0xD36..0xD4C` and work `0x40..0x70`, `0x628..0x634`.
- `corner`: event `0xD40..0xD44`, work `0xC0..0xD8`, matrix stack state
  (`depth`, `capacity`, current pointer `0x20010000`) and the 64-byte current
  matrix slot.

Platform calls made by `SlipAngleCtrl` (assist gate/state) are stubbed with
trampolines; D3DX matrix multiply / rotation-axis / transform-normal and
`D3DXVec3Normalize` are implemented in Python with the same operation order as
the original thunks.

## Status of Batch 1 (road friction)

No separate Unicorn/road-friction verification script from Batch 1 was
preserved, so the Batch 1 oracle result is **independently unverified** and is
tracked only by its behaviour test (`tools/tests/test_wheel_dynamics.cpp`).

## Batch 3 — collision response

Same image and address convention. `collision_oracle.py` extends the base
oracle with an x87 model of the `D3DXVec3Normalize` import thunk
(`0x4393E8`, stdcall 2 args, 24-bit rounding, `1.1920928955078125e-7`
identity epsilon, `1.1754943508222875e-38` minimum normal, `±inf` on
overflow); `collision_runner.cpp` is the native runner and
`compare_collision.py` drives both.

```sh
# 5. Build the collision runner (same cl line as step 2, replacing
#    drift_runner.cpp with collision_runner.cpp and /Fe:collision_runner.exe).
#    Both compare_collision.py and compare_wall_response.py use it.

# 6. Compare 1,580 deterministic cases (exit code 0 only on zero mismatches).
python tools/matching/unicorn/compare_collision.py \
  --image unpacked_image.bin --runner collision_runner.exe
```

| Routine | PC address | Cases | Seed base | Expected output |
| --- | --- | --- | --- | --- |
| `set_collision_timer` | `0x004A47F0` | 120 | 1000 | `timer: 120 cases, 0 mismatches` |
| `calc_rebound_heading` | `0x00503380` | 160 | 2000 | `rebound: 160 cases, 0 mismatches` |
| `calc_rebound_heading_float` | `0x005033F0` | 300 | 3000 | `reboundf: 300 cases, 0 mismatches` |
| `pc_direction_xz` | `0x00487790` | 400 | 4000 | `dir: 400 cases, 0 mismatches` |
| `contact_matrix` | `0x004A63C0` | 200 | 5000 | `contact: 200 cases, 0 mismatches` |
| `maximum_velocity_check` | `0x004A65C0` | 200 | 6000 | `maxvel: 200 cases, 0 mismatches` |
| `calc_wall_impact_angle` | `0x005034C0` | 200 | 7000 | `impact: 200 cases, 0 mismatches` |
| **Total** | | **1580** | | `total: 1580 cases, 0 mismatches` |

Every case reseeds `random.Random(seed_base + index)` before generating its
inputs, so each case is independent of the others. Compared outputs, byte for
byte:

- `timer`, `rebound`, `reboundf`: the full 0x1000-byte event buffer.
- `dir`: 32-bit float bits of `out_x` and `out_z`.
- `contact`: the full 0x1000-byte work buffer plus matrix stack state
  (`depth`, `capacity`, current pointer `0x20010000`).
- `maxvel`: the full 0x1000-byte work buffer, the boolean return value and the
  matrix stack state.
- `impact`: the 64-bit double bits of the x87 return value (ST0).

Inputs cover zero/negative/overflow magnitudes, `|lateral| == magnitude`
boundaries, the `1e-4` direction-length threshold, equal endpoints, zero
normals, and orthogonal/affine matrices. `impact` keeps `|dot| < 0.999`
because the PC CRT `acos` error path enters the matherr machinery, which the
oracle does not map; parallel walls are covered by the zero-wall case (the
native routine returns the same indefinite NaN).

## Batch 4 — wall response chain

`collision_oracle.py` and `collision_runner.cpp` also drive the complete wall
response chain through one shared 0x4000-byte context buffer (`CTX_*` offsets
in `collision_oracle.py` mirror `namespace ctx` in `collision_runner.cpp`):

| Region | PC globals |
| --- | --- |
| stage records (4 x 0x78) / descriptors / fallback | `[0x7D33BC]`, `[0x7D33C4]`, record `+0x14`, `[0x7D2DF4]` |
| crush / friction entrapment tables | `0x5E0F20`, `0x5E1FA0` |
| route choices / selection / save block | `0x7D39A0`, `[0x7D3188]`, `0x7DE418` (byte 0 = level) |
| sound queue entries / cursors / control | `0x9563E8`, `0x9560C0` + `0x956124`, `0x79FCC7` |
| stage property cache | `0x635F2C` / `0x635F30` |
| rotation globals / slot / mode / clock / auto gates | `0x5E302C`, `0x5E3030`, `0x7DD138`, `0x780258`, `0x7F1938`, `0x836374`, `0x830394`, `0x8361B4` |
| matrix stack | `0x89B564` (current), `0x89B568` (depth), `0x89B56C` (capacity) |

`collision_oracle.py` adds an x87 model of the `D3DXMatrixRotationY` thunk
(`0x4393DC`, stdcall 2 args) and patches the guest descriptor pointers at
record `+0x14` before each run. The native runner reads the same context
layout and calls the explicit native replacements (`WallReboundContext`,
`PcStageViews`, `PcRouteContext`, `PcSoundQueue`, `PcMatrixStack`).

```sh
# 7. Compare 2,000 deterministic cases (exit code 0 only on zero mismatches).
python tools/matching/unicorn/compare_wall_response.py \
  --image unpacked_image.bin --runner collision_runner.exe
```

| Routine | PC address | Cases | Seed base | Expected output |
| --- | --- | --- | --- | --- |
| `pc_find_stage_record` | `0x0044C8D0` | 100 | 8000 | `stagefind: 100 cases, 0 mismatches` |
| `pc_stage_number` | `0x0044DC50` | 100 | 8100 | `stagenum: 100 cases, 0 mismatches` |
| `pc_stage_property` | `0x0044C940` | 100 | 8200 | `stageprop: 100 cases, 0 mismatches` |
| `check_crush_entrapment_length` | `0x005036C0` | 150 | 8300 | `crush: 150 cases, 0 mismatches` |
| `check_friction_entrapment_length` | `0x00503720` | 150 | 8400 | `frictioncheck: 150 cases, 0 mismatches` |
| `pc_pack_route` | `0x004503D0` | 100 | 8500 | `pack: 100 cases, 0 mismatches` |
| `pc_unpack_route` | `0x00450490` | 100 | 8600 | `unpack: 100 cases, 0 mismatches` |
| `pc_save_route_progress` | `0x00456820` | 150 | 8700 | `saveroute: 150 cases, 0 mismatches` |
| `pc_set_route_choice` | `0x00451140` | 200 | 8800 | `setchoice: 200 cases, 0 mismatches` |
| `pc_get_route_choice` | `0x00451350` | 250 | 8900 | `getchoice: 250 cases, 0 mismatches` |
| `pc_enqueue_sound` | `0x00424940` | 150 | 9000 | `enqueue: 150 cases, 0 mismatches` |
| `calc_friction_status` | `0x00503BF0` | 200 | 9100 | `frictionstatus: 200 cases, 0 mismatches` |
| `cw_rebound_status` | `0x00503A20` | 250 | 9200 | `reboundstatus: 250 cases, 0 mismatches` |
| **Total** | | **2000** | | `total: 2000 cases, 0 mismatches` |

Compared outputs, byte for byte:

- `stagefind`, `stagenum`, `stageprop`, `pack`, `getchoice`: the return value
  (PC pointer converted to a record index / raw `EAX`) and the full 0x4000-byte
  context buffer.
- `unpack`, `saveroute`, `setchoice`, `enqueue`: the full context buffer.
- `crush`, `frictioncheck`: the return value, event buffer and context buffer.
- `frictionstatus`, `reboundstatus`: the full 0x1000-byte event, 0x1000-byte
  work buffer and 0x4000-byte context buffer (including matrix arena and
  stack state).

Inputs cover stage lookup hits/misses/duplicates/empty counts, entrapment
table sentinels and boundary positions, route choice values, save-progress
orderings, sound queue dedup/cursor wrap, zero and non-unit normals, zero
tangent vectors, NaN-free special angles and the crush/assist/regular heading
branches. Route indices stay in `0..15` and stage numbers in `0..63` so both
the PC bytes and the native validation paths stay in their documented domain.

## Ghost record functions (0x4664B0, 0x4665E0, 0x466DD0, 0x467A50)

`compare_ghost_record.py` drives the reconstructed
`tools/matching/data/src/game/ghost_record.cpp` (compiled with MSVC 14.44) and
the original PC bytes in Unicorn through 16 scenarios (34 compared output
lines): early-return gates, the full record build with checksum, negative
colour lookup, downloaded-ghost tag/copy paths and the ranking-save paths.

Build the x86 runner (from a VS2022 developer prompt; the forced include only
declares the test name buffer that replaces the absolute PC address
`0x830C10`; the matching build uses the address):

```sh
cl /nologo /O2 /EHsc /I tools\matching\data\include ^
  /DGHOST_NAME_ADDR=test_name_buf /FI tools\matching\unicorn\ghost_name_hook.h ^
  /Fe:ghost_record_runner.exe tools\matching\unicorn\ghost_record_runner.cpp ^
  tools\matching\data\src\game\ghost_record.cpp
```

```sh
python tools/matching/unicorn/compare_ghost_record.py \
  --image unpacked_image.bin --runner ghost_record_runner.exe
# expected: ghost record: 34 lines, 0 mismatches (16 scenarios)
```

Compared outputs: the 0x120-byte record header (magic, time, 15x4 lap table,
count, CRC, size, name, car byte), the 0x7F92C4 flag, the return AL values and
the call log (call counts, 449A60 copy arguments, 449A80 input length and
pre-call CRC, 4675F0 id/name).

Note: `0x466DD0` and `0x467A50` contain 14-byte protection junk blocks
(`eb 0e "Ma0WyG1km" ...`) at their recorded start and before the epilogue, so
compiler output cannot reproduce their full recorded byte ranges.

## PMT loader functions (0x42E490, 0x42E4F0, 0x42E850, 0x42E8C0, 0x42E9C0, 0x42EAC0, 0x42FE20, 0x430090, 0x430120)

`compare_pmt_loader.py` drives the reconstructed
`tools/matching/data/src/game/pmt_loader.cpp` (compiled with MSVC 14.44) and the
original PC bytes in Unicorn through 13 scenarios (349 compared output lines). The cases cover
object load (2 objects), object creation failure, slot replacement during Unlock and Release,
texture load (cube + ordinary),
texture failure, separate system and table bases, cursor changes during creation,
a fixed sentinel and a sentinel changed by Release. The four streaming cases cover
normal loading, cursor changes during creation, texture creation failure and data clearing.

Build the x86 runner (same manual `INCLUDE`/`LIB` setup as the other runners; the
forced `/DPMT_RUNNER` drops the kernel32 `dllimport` on `ResumeThread` so the
harness stub links):

```sh
cl /nologo /O2 /EHsc /DPMT_RUNNER /I tools\matching\data\include ^
  /Fe:pmt_loader_runner.exe tools\matching\unicorn\pmt_loader_runner.cpp ^
  tools\matching\data\src\game\pmt_loader.cpp
```

```sh
python tools/matching/unicorn/compare_pmt_loader.py \
  --image unpacked_image.bin --runner pmt_loader_runner.exe
# expected: pmt loader: 349 lines, 0 mismatches (13 scenarios)
```

The oracle maps the `0x590000`-byte image at `0x400000` plus the bank/system/
video/device/stub/handle/heap/stack regions, hooks the device vtables
(`CreateVertexBuffer`, `CreateIndexBuffer`, `Release`, `Lock`, `Unlock`), the D3DX
from-memory texture thunks (`0x439412`, `0x439406`, `0x43940c`) and the callees
`40FD70`, `440D50/90/70/10/30`, `4239C0/CF0/E30/BD0`, `411940`, `411A50`,
`49A650`, `536D82` (`__stdcall`), `4021B0` and `malloc`. `40FD70` receives its
arguments in registers (record EAX, material ECX, group EDX); `0x430120` reads the
slot from ESI, which `0x42FE20` sets up. Compared outputs: object/texture handle
arrays, buffer contents, material call log, bank cursor globals, stream state
globals, block relocations and slot fields.

## Stream-thread job helpers (0x423400, 0x423F90, 0x424080, 0x424430, 0x4244F0, 0x424580)

`compare_stream_jobs.py` drives the reconstructed
`tools/matching/data/src/m4/stream_jobs.cpp` and the
original PC bytes in Unicorn through 38 scenarios (190 compared output lines):
file-cache slot reservation (hit, new slot, cursor wrap, key/subkey distinction,
`users == 0` hit, duplicate keys, unsigned wrap, last free slot, skipping busy slots),
cached path reset with adjacent bytes preserved, pool init (count 0, count 1/2/3, semaphore flag), pool alloc
(empty, 3 nodes over 4 calls, wait failure, wait success, empty with semaphore),
pool free (empty, 2 nodes, 1 node, wait failure, wait success), pool
init/alloc/alloc/free integration, and request cancel (early `0x80000000` return,
match in queue A, B, both, last node, not found, wait failures on A/B).

Build the x86 runner (same manual `INCLUDE`/`LIB` setup as the other runners):

```sh
cl /nologo /O2 /EHsc /DSTREAM_JOBS_RUNNER /I tools\matching\data\include ^
  /Fe:stream_jobs_runner.exe tools\matching\unicorn\stream_jobs_runner.cpp ^
  tools\matching\data\src\m4\stream_jobs.cpp
```

```sh
python tools/matching/unicorn/compare_stream_jobs.py \
  --image unpacked_image.bin --runner stream_jobs_runner.exe
# expected: stream jobs: 190 lines, 0 mismatches (6 functions)
```

The oracle maps the `0x590000`-byte image at `0x400000` plus stack, heap, table,
pool, job/object and queue-node regions and hooks the IAT targets resolved from
the stub emulation: `0x596114` `WaitForSingleObject`, `0x596118`
`CreateSemaphoreA`, `0x59611c` `ReleaseSemaphore`, `0x596124` `ResumeThread`
(`0x596120` is `SuspendThread`), `0x580253` (`g_753d2c` malloc) and the cancel
callback stub. Register calling conventions match the PC code: `423400` key in
EBX / subkey in EDI / out on the stack; `423F90` id in ESI; `424430` count in
EAX / pool in EBX / stride in EDI / createSem on the stack; `4244F0` pool in
EAX; `424580` pool in EAX / node in ESI. Compared outputs: return values, slot
table, pool head/tail/semaphore and all node links, allocation sizes and offsets,
and the call trace of wait/create/release/resume/malloc/cancel.

## Image draw 0x42A0A0

`compare_sprite_image.py` drives the reconstructed
`tools/matching/data/src/m4/sprite_image.cpp` (compiled with MSVC 14.44) and the
original PC bytes in Unicorn through 19 scenarios (79 compared output lines):
missing global sprite, direct texture, token/bank resolution (loaded bank,
wrong bank state, bank `>= 0x4b`, null texture handle, last valid bank 74),
default rect from the texture size, partial left/right and top/bottom rects,
right-edge crop boundaries (width 1, 2, >2), mirror flags (bit 0/1, including
`e = flags ^ 2`), centre modes (`flags & 4` zero, `flags & 8` half extent, both),
screen scale globals `0x740c94`/`0x740c98`, zero scale sign bits and negative
rect extents.

Build the x86 runner (same manual `INCLUDE`/`LIB` setup as the other runners):

```sh
cl /nologo /O2 /EHsc /I tools\matching\data\include ^
  /Fe:sprite_image_runner.exe tools\matching\unicorn\sprite_image_runner.cpp ^
  tools\matching\data\src\m4\sprite_image.cpp
```

```sh
python tools/matching/unicorn/compare_sprite_image.py \
  --image unpacked_image.bin --runner sprite_image_runner.exe
# expected: sprite image: 79 lines, 0 mismatches (19 scenarios)
```

The oracle maps the `0x590000`-byte image at `0x400000` plus stack, trampoline,
stub and fake-object regions, installs the game x87 control word `0x007F`
through `fldcw`, and hooks: the fake texture vtable slot `+0x44`
(`GetLevelDesc`, this on the stack, stdcall 3 args, `D3DSURFACE_DESC` Width at
`+0x18`/Height at `+0x1c`), the `D3DXMatrixTransformation2D` thunk `0x439400`
(IAT slot `0x596294`, stdcall 7 args), the fake sprite vtable slots `+0x14`
(`SetTransform`) and `+0x24` (`Draw(tex, rect, 0, 0, color)`). The original
function takes the record in ESI (live-in LTCG register argument). Compared
outputs: `GetLevelDesc` call trace, the seven D3DX arguments (null pointers,
scale/rotation/translation float bits), the 16 matrix floats passed to
`SetTransform`, the final `Draw` texture/rect/color and the absence of calls on
early-return paths. The runner stub implements the same D3DX matrix formula
(`diag(Sx,Sy,1,1)`, multiplied by `Rz(rotation)` when non-zero, then translation
added) and sets `_PC_24`.

The remaining two thunks have no Unicorn harness: `FUN_4b0780` (`0x4B0780`) is a
5-byte tail jump to `0x4B0590` emitted by `getters.cpp`, and `FUN_438d10`
(`0x438D10`) is the `sub ecx, 0x14; jmp 0x4380D0` adjustor thunk emitted by the
multiple-inheritance class `C_4380a0` in `m6_task_objs.cpp` (verified by
compiling the class with MSVC 14.44 and inspecting the object).
