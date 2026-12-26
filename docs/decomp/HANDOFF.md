# OR2-Mod decompilation handoff

Work on `decomp` only. This branch started from `main` at `49c933ee8e1576b02e6d4befbc000a2eed6e5339`. Leave merging and release builds to the maintainer.

## Required before calling any function complete

**Every recovered PC function must match the original Steam build byte for byte over its full recorded address range.** This applies to existing verification work too. Keep earlier behavior-only results open until independently reproduced and byte matched. Use Lindbergh for leads only.

1. Check the PC address and size in `tools/matching/data/functions.csv`. Put the matching implementation in `tools/matching/data/src/` and follow the existing symbol mapping conventions. Keep portable client integration distinct from the original compiler build.
2. Use the matching toolchain (Visual C++ 13.10.3077 with whole-program optimization). From the repository root, replace `FUNCTION_NAME` with the mapped symbol and run these commands.

```sh
python tools/matching/mtool.py diff -v FUNCTION_NAME
python tools/matching/mtool.py diff
python tools/matching/mtool.py report
```

3. Check the actual output. Require an explicit `MATCH` at the expected PC address and size in both comparisons. The command can exit successfully on a mismatch or missing symbol. The full diff saves results for the report. Check for lost matches against the previous baseline.
4. Verify the full byte count and zero differing bytes after resolving relocations through the verified symbol map. Validate any learned mappings independently. If the tool leaves any bytes unchecked, add a reproducible full-range check before claiming completion. Never mask differences, shorten ranges, copy original machine code into the implementation or weaken the matcher.
5. Commit the verification scripts, tests and updated evidence with each function. Record the PC build hash, address, size, compiler flags, exact commands, compared bytes, differing bytes and coverage change. Retain behavior tests as a separate check.

If even one byte differs, record the first differing offset and investigate. If blocked, push a clearly labeled **WIP** checkpoint with the reason and next step. Exclude it from completed functions and matched totals. Passing gameplay tests, a high similarity score or unavailable tools never waive this requirement.

## Priority for the next 72–120 hours

Work continuously on `decomp` for 72 hours from the time you read this update. Continue to 120 hours total if actionable work remains and your session permits. Record the UTC start and latest checkpoint in [PROGRESS.md](PROGRESS.md). Move straight to the next function after each push. If blocked, document the missing evidence and choose another target. If interrupted, leave the exact next step for resumption.

**Recover missing PC functions.** Start with collision response, then traffic and rival AI, race flow and checkpoints. Check the [matching report](../../tools/matching/data/PROGRESS.md), [function map](FUNCTION_MAP.md), callers and existing C++ before selecting a target. An unmatched function may already be implemented. If it is complete, move on unless a demonstrated discrepancy needs fixing. Prioritize missing bodies, stubs and incomplete paths that affect gameplay.

1. Record the PC address, callers and missing behavior. Use Lindbergh symbols as clues. Verify inputs, branches, layout, constants and outputs against the Steam PC build.
2. Implement the missing logic in its owning C++ component. Add a regression test that exposes the original gap and covers normal and boundary inputs. Leave uncertain behavior out of the live path.
3. **Commit the actual verification scripts** under `tools/matching/` or extend the existing oracle. Include dependency versions, input hashes, address convention, seeds or fixtures, exact commands, expected output and mismatch counts. Accept local game paths as arguments. Make mismatches fail the command. A reviewer must be able to repeat the comparison from a clean checkout with their own game files.
4. **Commit and push each completed function or standalone task immediately** to `origin/decomp`. Include its implementation, tests, verification scripts and evidence together. Identify the function and PC address or task in the commit subject. Check the staged diff, run relevant tests and confirm the remote commit before starting the next item. Preserve concurrent changes and never force-push. Do not wait for a batch to accumulate.

First, publish the existing road friction verification scripts and Batch 2 Unicorn harness, including the generator for all 1,440 cases. If unavailable, mark those results as independently unverified and proceed with missing functions. Track newly implemented functions, existing functions tested and tool-confirmed byte matches separately. Record changes to matched function and byte totals only when measured.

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
- Update the section below with the last reviewed routine, changed paths, test results, uncertainties and next task. Push each completed function or task separately to `decomp` for review. Do not merge into `main`.

## Current handoff

Continuous work window started `2026-12-25 23:05 UTC`; latest checkpoint `2026-12-26 01:15 UTC`.

Task 7 — matching toolchain restored (VC 13.10.3052 Toolkit 2003) and coverage measured.

- Last reviewed routines: full `mtool.py diff` over 6,003 mapped functions (no new function
  reconstructed in this task). Measured byte-matched totals now recorded in
  `tools/matching/data/PROGRESS.md`: 5,011 / 7,338 functions (68.29 %), 621,616 /
  1,599,953 bytes (38.85 %); game 3,668 / 4,908 (74.74 %), 486,877 / 1,132,862 bytes
  (42.98 %); crt 326 / 874; demonware 1,017 / 1,379; dxerr/vorbis/zlib 0. The previous
  recorded baseline (2,699 / 7,267; 199,099 bytes; game 2,371 / 4,837, 151,816 bytes)
  was stale (the tree already contained unmeasured matches, especially demonware, and
  `functions.csv` now has 7,338 counted functions). Of the 21 functions reconstructed in
  Batches 5–8, only `FUN_4b0780` (5-byte tail jump) byte matches; the other 20 are WIP
  DIFFs (scores 0.043–0.800) to iterate toward matches.
- Changed paths: `tools/matching/toolkit_extract.py` (new),
  `tools/matching/objdump_shim.py` + `objdump_shim.bat` (new),
  `tools/matching/unicorn/unpack_image.py` (new `--imports-out` / `--ref-exe` outputs),
  `tools/matching/data/PROGRESS.md`, `docs/decomp/{PROGRESS.md,HANDOFF.md}`.
- Test results: `toolkit_extract.py` extracted 182 files (hash-identical to the working
  tree); `cl.exe` reports 13.10.3052; `mtool.py build` links 795 objects + 9,139 stub
  symbols with `link /LTCG`; `mtool.py diff` → 4,671/6,003 match, 1,332 DIFF;
  `mtool.py report` regenerated; `unpack_image.py --ref-exe` reproduces the image
  SHA-256 `9c44ba7d…4d3b` and an equivalent 180-slot import map; `git diff --check`
  clean. Commands are in [PROGRESS.md](PROGRESS.md).
- Uncertainties: the compiler is Toolkit 2003 build 3052, not the 3077 recorded in the
  EXE Rich header, so codegen differences (the existing `NONMATCHING` "3052 vs 3077"
  notes) cannot be closed with this compiler; the reference PE is a local copy with a
  synthetic `.idata` section because the Steam stub overwrote the original
  OriginalFirstThunk tables; 162 DIFF functions carry no `NONMATCHING` marker (20 of
  them the Batch 5–8 WIP reconstructions, e.g. `FUN_42a0a0`, PMT loader, stream jobs,
  ghost record; others such as `0x57A960`/`0x579880`); 1,167 of 1,169 parsed
  `NONMATCHING` markers still differ, 2 (`0x4135C0`, `0x48E440`) now match.
- Next task: iterate the 20 WIP reconstructions from Batches 5–8 toward byte matches
  with the restored `mtool.py` (`diff -v NAME`, `show NAME`, `try NAME N`), starting
  with the highest-scoring / smallest diffs (`FUN_4244f0` 0.800, `FUN_423400` 0.780,
  `FUN_424580` 0.718, `FUN_466dd0` 0.686), committing each matched function with
  PC address, size, compared bytes and differing bytes.

Previous task — Batch 7 stream-thread job helpers reconstructed (`9b09172`).

- Last reviewed routines: `FUN_42e490` `0x0042E490` (82 bytes), `FUN_42e4f0`
  `0x0042E4F0` (849), `FUN_42e850` `0x0042E850` (97), `FUN_42e8c0` `0x0042E8C0`
  (253), `FUN_42e9c0` `0x0042E9C0` (254), `FUN_42eac0` `0x0042EAC0` (108),
  `FUN_42fe20` `0x0042FE20` (617), `FUN_430090` `0x00430090` (144), `FUN_430120`
  `0x00430120` (209) reconstructed in
  `tools/matching/data/src/game/pmt_loader.cpp` (2,613 recorded bytes).
  `compare_pmt_loader.py` → 8 scenarios / 249 lines / 0 mismatches.

Previous task — Batch 5 ghost record functions reconstructed (`af16908`).

- Last reviewed routines: `FUN_4664b0` `0x004664B0` (300 bytes), `FUN_4665e0`
  `0x004665E0` (186), `FUN_466dd0` `0x00466DD0` (126), `FUN_467a50` `0x00467A50`
  (100) reconstructed in the new matching source
  `tools/matching/data/src/game/ghost_record.cpp` (712 recorded bytes). The
  `compare_ghost_record.py` harness (16 scenarios / 34 lines / 0 mismatches)
  remains committed. Status stays **behavior tested**.

Previous task — Batch 3 collision response and Batch 4 wall response chain verified against the PC
build (`6426a58`, `37bac9d`).

- Last reviewed routines: Batch 3 `set_collision_timer` `0x004A47F0`, `calc_rebound_heading`
  `0x00503380`, `calc_rebound_heading_float` `0x005033F0`, `pc_direction_xz` `0x00487790`,
  `contact_matrix` `0x004A63C0`, `maximum_velocity_check` `0x004A65C0`,
  `calc_wall_impact_angle` `0x005034C0` (1,580 cases / 0 mismatches via
  `tools/matching/unicorn/compare_collision.py`); Batch 4 `pc_find_stage_record` `0x0044C8D0`,
  `pc_stage_number` `0x0044DC50`, `pc_stage_property` `0x0044C940`,
  `check_crush_entrapment_length` `0x005036C0`, `check_friction_entrapment_length` `0x00503720`,
  `pc_pack_route` `0x004503D0`, `pc_unpack_route` `0x00450490`, `pc_save_route_progress`
  `0x00456820`, `pc_set_route_choice` `0x00451140`, `pc_get_route_choice` `0x00451350`,
  `pc_enqueue_sound` `0x00424940`, `calc_friction_status` `0x00503BF0`, `cw_rebound_status`
  `0x00503A20` (2,000 cases / 0 mismatches via `tools/matching/unicorn/compare_wall_response.py`).
  All 24 were already implemented in `pc_wall_response.cpp` / `pc_wall_rebound.hpp` /
  `pc_contact.cpp` / `pc_crash.cpp`; no production code changed, no discrepancy found.
- Changed paths: `tools/matching/unicorn/{collision_oracle.py,collision_runner.cpp,compare_collision.py,compare_wall_response.py,README.md}`,
  `docs/decomp/{PROGRESS.md,FUNCTION_MAP.md,HANDOFF.md}`.
- Test results: both comparison scripts re-run locally on Windows after the runner rebuild
  (`compare_collision.py` 1580/0, `compare_wall_response.py` 2000/0, ~2m17s); `git diff --check`
  clean. Linux Premake suite and `mtool.py` byte matching still skipped (no Linux/Premake, no
  VC7.1 toolchain); statuses stay `behavior tested`.
- Uncertainties: oracle models the x87 unit at 24-bit precision and D3DX matrix helpers in
  Python; `calc_wall_impact_angle` avoids `|dot| >= 0.999` because the PC CRT `acos` matherr
  path is not mapped. Batch 1 oracle remains independently unverified.
- Next task: traffic and rival AI (Batch 5), then race flow and checkpoints.

Previous task — Batch 2 Unicorn harness published (`f19ee9a`).

- Published `tools/matching/unicorn/` (`README.md`, `unpack_image.py`, `pc_oracle.py`,
  `compare_drift.py`, `gen_drift_vectors.py`, `drift_runner.cpp`). `unpack_image.py`
  reproduces the `0x590000`-byte image hash `9c44ba7d…4d3b` from retail `OR2006C2C.EXE`;
  `compare_drift.py` reproduces `total: 1440 cases, 0 mismatches` (curve 300/seed 7,
  `RearGripCtrl` 400/seed 8, `SlipAngleCtrl` 580/seed 1, `CorneringCtrl` 160/seed 5) and
  exits 1 on mismatch; `gen_drift_vectors.py` reproduces the committed vectors exactly.
- Batch 1 (road friction) oracle result is marked **independently unverified** — no script
  was preserved; behaviour test `test_wheel_dynamics.cpp` only.
- Changed paths: `tools/matching/unicorn/*` (new), `docs/decomp/PROGRESS.md`,
  `docs/decomp/FUNCTION_MAP.md`, `docs/decomp/HANDOFF.md`.
- Test results: harness re-run locally on Windows (`python compare_drift.py --image
  <image> --runner <runner>` → 1440/0; `gen_drift_vectors.py` diff clean); `git diff --check`
  clean. Linux Premake suite, `control-tests` and `mtool.py` byte matching still skipped
  (no Linux/Premake and no VC7.1 toolchain on this machine); no function is byte matched.
- Next task: Batch 3 collision response verification (oracle comparison + repo test), then
  missing PC functions (collision response → traffic/rival AI → race flow/checkpoints).

Previous batch: Batch 2 (drift transitions) reviewed against the PC Steam build on 2026-12-26.

- Last reviewed routines: `RearGripCtrl` `0x004A2FA0`, rear-grip curve helper `0x004A3260`, `SlipAngleCtrl` `0x004A3310`, `CorneringCtrl` `0x004A3950` (Lindbergh `RearGripCtrl 0x08062554`, `SlipAngleCtrl 0x0806289C`, `CorneringCtrl 0x080630FA`). All were already implemented in `pc_common_control.cpp` and reportedly reproduced the tested PC outputs. No production code changed.
- Changed paths: `tools/tests/test_drift_transitions.cpp` (new), `tools/premake/targets.json`, `tools/premake/cases.json`, `docs/decomp/FUNCTION_MAP.md`, `docs/decomp/PROGRESS.md`, `docs/decomp/HANDOFF.md`.
- Test results: `test_drift_transitions` built and passed locally on Windows/MSVC (`drift transitions: 403 checks passed`). A Unicorn harness running the original PC bytes matched the native functions bit-for-bit over 1,440 synthetic cases (curve 300, `RearGripCtrl` 400, `SlipAngleCtrl` 580, `CorneringCtrl` 160). Linux Premake suite, `control-tests`, the repo PC oracle and `mtool.py` byte matching were skipped; reasons are in [PROGRESS.md](PROGRESS.md).
- Uncertainties: no function is byte matched. The Lindbergh body comparison for these four routines was not done (symbols only). The Unicorn harness is a local scratch tool; only the derived vectors are committed.
- Next task: publish the existing verification scripts, then recover the first missing collision response routine.

Previous batch: Batch 1 (road friction input to tire grip) — `GetRoadMu` `0x00500B30`, `assMuControl` `0x00518420`, `tire_grip` `0x00500C60` (Lindbergh `GetRoadMu`, `assMuControl`, `CalcTireGrip`), plus the `DrivingControl` `0x00502C90` call order; tests in `tools/tests/test_wheel_dynamics.cpp` (`139422 checks passed`).
