# Decompilation progress (decomp branch)

Per-batch record of verification work on the `decomp` branch. Binary coverage totals live in
the matching report: [`tools/matching/data/PROGRESS.md`](../../tools/matching/data/PROGRESS.md).
Behavioural test results below are kept separate from binary coverage; no function in this
batch is byte matched.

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
  content differs). The pin was not modified.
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
