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
