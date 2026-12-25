# OR2-Mod decompilation handoff

Work on `decomp` only. This branch started from `main` at `49c933ee8e1576b02e6d4befbc000a2eed6e5339`. Leave merging and release builds to the maintainer.

## First batch

1. Read [the matching report](../../tools/matching/data/PROGRESS.md) and [the test guide](../ports.md#extended-linux-regression-suite). Check existing mappings and tests before adding code.
2. Open [pc_wheel_dynamics.hpp](../../src/client/game/driving/pc_wheel_dynamics.hpp) and [pc_wheel_dynamics.cpp](../../src/client/game/driving/pc_wheel_dynamics.cpp). Trace the inputs to the existing wheel calculation. Start with the road friction input supplied to tire grip. Check whether another component already implements it.
3. Use the local Lindbergh `Jennifer/Jennifer` symbols `DrivingControl`, `GetRoadMu` and `CalcTireGrip` as leads. Verify the corresponding call order, inputs, memory layout, constants and outputs against the PC Steam `OR2006C2C.EXE`. Record the exact reference build and address convention. If evidence is missing, document the gap and leave the live path unchanged.
4. Add a focused regression test with PC-derived expected values. Cover normal and low grip and a boundary case. Keep the change small enough to review independently.
5. Continue with drift transitions, collision response, traffic and rival AI, then race flow and checkpoints. Finish and document one batch before moving on.

## Where work belongs

| Path | Contents |
| --- | --- |
| `src/client/game/driving/` | Vehicle physics, steering, drifting, suspension and collision |
| `src/client/game/platform/` | Existing race, traffic and platform game routines |
| `src/client/component/` | Client integration and enhancements |
| `tools/matching/` | Matching tools and generated evidence |
| `docs/decomp/` | Research, function map, progress and handoff |

Follow the existing owner of each routine. Extend related C++ files, keep helpers local and use clear names in the H1-Mod and IW7-Mod style. Avoid duplicate implementations, one file per function and unrelated formatting changes. Use Premake 5. Keep experimental work out of production builds. Never commit retail executables, archives, memory dumps or game assets.

## Verification

Run from the repository root on Linux with Premake 5 beta 2 and the documented dependencies.

```sh
premake5 gmake2
make -C build/host config=debug -j2
build/host/bin/Debug/control-tests

python3 tools/suite.py configure build/tests
make -C build/tests config=debug -j2 test_wheel_dynamics test_steering test_suspension
python3 tools/suite.py run build/tests wheel_dynamics steering_resistance suspension_tire_load
git diff --check
```

Add the relevant suite targets for later batches. Record skipped checks and why. Pushes to `decomp` do not automatically run the main-branch workflow. Report local and Actions results separately.

## What to leave for review

Create these files alongside this handoff as evidence becomes available.

- `FUNCTION_MAP.md` — one row per PC function with PC address, arcade symbol, C++ location, evidence, differences and status. Use **candidate**, **behavior tested** or **byte matched**. Only the matching tool can establish a byte match.
- `PROGRESS.md` — list each batch, tests run, results and remaining gaps. Link to the matching report for totals. Keep behavioral test results separate from binary coverage.
- Update the section below with the last reviewed routine, changed paths, test results, uncertainties and next task. Commit each batch separately and push to `decomp` for review. Do not merge into `main`.

## Current handoff

Batch 2 (drift transitions) reviewed against the PC Steam build on 2026-12-26.

- Last reviewed routines: `RearGripCtrl` `0x004A2FA0`, rear-grip curve helper `0x004A3260`, `SlipAngleCtrl` `0x004A3310`, `CorneringCtrl` `0x004A3950` (Lindbergh `RearGripCtrl 0x08062554`, `SlipAngleCtrl 0x0806289C`, `CorneringCtrl 0x080630FA`). All were already implemented in `pc_common_control.cpp` and match the PC bytes; no production code changed.
- Changed paths: `tools/tests/test_drift_transitions.cpp` (new), `tools/premake/targets.json`, `tools/premake/cases.json`, `docs/decomp/FUNCTION_MAP.md`, `docs/decomp/PROGRESS.md`, `docs/decomp/HANDOFF.md`.
- Test results: `test_drift_transitions` built and passed locally on Windows/MSVC (`drift transitions: 403 checks passed`). An Unicorn harness running the original PC bytes matched the native functions bit-for-bit over 1,440 synthetic cases (curve 300, `RearGripCtrl` 400, `SlipAngleCtrl` 580, `CorneringCtrl` 160). Linux Premake suite, `control-tests`, the repo PC oracle and `mtool.py` byte matching were skipped; reasons are in [PROGRESS.md](PROGRESS.md).
- Uncertainties: no function is byte matched. The Lindbergh body comparison for these four routines was not done (symbols only). The Unicorn harness is a local scratch tool; only the derived vectors are committed.
- Next task: batch 3, collision response.

Previous batch: Batch 1 (road friction input to tire grip) — `GetRoadMu` `0x00500B30`, `assMuControl` `0x00518420`, `tire_grip` `0x00500C60` (Lindbergh `GetRoadMu`, `assMuControl`, `CalcTireGrip`), plus the `DrivingControl` `0x00502C90` call order; tests in `tools/tests/test_wheel_dynamics.cpp` (`139422 checks passed`).
