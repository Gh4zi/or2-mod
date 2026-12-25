# OR2-Mod agent handoffs

**Codex working on main** — Start with [BUILD_HANDOFF.md](BUILD_HANDOFF.md) for build fixes, GitHub Actions and the full Premake migration.

**Decompilation agent** — Follow the [current instructions on decomp](https://github.com/Gh4zi/OR2-Mod/blob/decomp/docs/decomp/HANDOFF.md). The original briefing below is retained for reference and applies only to that branch.

---

# OR2-Mod decompilation handoff

Work on `decomp` only. This branch started from `main` at `49c933ee8e1576b02e6d4befbc000a2eed6e5339`. Leave merging and release builds to the maintainer.

## First batch

1. Read [the matching report](../tools/matching/data/PROGRESS.md) and [the test guide](ports.md#extended-linux-regression-suite). Check existing mappings and tests before adding code.
2. Open [pc_wheel_dynamics.hpp](../src/client/game/driving/pc_wheel_dynamics.hpp) and [pc_wheel_dynamics.cpp](../src/client/game/driving/pc_wheel_dynamics.cpp). Trace the inputs to the existing wheel calculation. Start with the road friction input supplied to tire grip. Check whether another component already implements it.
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

Create these files under `docs/decomp/` on `decomp` as evidence becomes available.

- `FUNCTION_MAP.md` — one row per PC function with PC address, arcade symbol, C++ location, evidence, differences and status. Use **candidate**, **behavior tested** or **byte matched**. Only the matching tool can establish a byte match.
- `PROGRESS.md` — list each batch, tests run, results and remaining gaps. Link to the matching report for totals. Keep behavioral test results separate from binary coverage.
- Update the current handoff in `docs/decomp/HANDOFF.md` on `decomp` with the last reviewed routine, changed paths, test results, uncertainties and next task. Commit each batch separately and push to `decomp` for review. Do not merge into `main`.

## Current handoff

No new functions verified on this branch yet. Start with the road friction input described above.
