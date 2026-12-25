# OR2-Mod build handoff for Codex

Work directly on `main`. Fix build and packaging issues and finish the migration to Premake 5. Keep the decompilation agent on [its own branch](https://github.com/Gh4zi/OR2-Mod/blob/decomp/docs/decomp/HANDOFF.md). Do not merge that branch, rewrite history or commit game files, SDKs, secrets or generated build outputs.

## Start here

1. Fetch origin, check the working tree and fast-forward `main`. Preserve concurrent edits. Read [premake5.lua](../premake5.lua), [the workflow](../.github/workflows/or2.yml), [platform instructions](ports.md) and [dependency setup](../deps/README.md).
2. Inspect the latest **push** runs for the current SHA. At `27e9159`, [run 29](https://github.com/Gh4zi/OR2-Mod/actions/runs/51852738142) passed host, Linux, Android and PS5. The tag-only release job was skipped. Other project-generation checks do not prove compilation, packaging or gameplay.
3. Reproduce each current failure from a clean checkout. Capture the first actionable error, fix its cause and add a regression check. Preserve Android's SDL2 installation via `APP_MODULES=SDL2` and Gradle dependency repositories for AAPT2. Do not disable checks or hide failures.
4. Check release packaging first. The Android upload is named `Android-debug`, while the draft release downloads `OR2-Mod-*`. Align the names or selection and validate the expected file list in a dry run. Keep debug artifacts clearly labeled. Do not create a tag or publish a release to test this.

## Finish the Premake migration

Use root `premake5.lua` and shared modules under `tools/premake/` as the source of truth. Keep the pinned Premake 5 beta 2 baseline unless a verified incompatibility requires a coordinated upgrade. Preserve SDK packaging tools, Gradle, shader compilers and native linkers where required. No project-owned build or dependency bootstrap should invoke CMake, even indirectly through a wrapper.

- Inventory tracked files with `git ls-files '*CMakeLists.txt' '*.cmake' '*CMakePresets*.json'` and `git grep -in cmake`. Trace active calls through scripts, CI, dependencies and docs. Record each target, source list, exclusions, defines, compiler flags, architecture, libraries, generated resources, tests and final package before removing its old recipe.
- Cover the root project, Linux, macOS, Windows, Xbox, PS4 and PS5 title projects, Vita and its tests, the FSR build and `src/client/component/render/common_sources.cmake`. Check Android and Switch for indirect dependencies too. Preserve optional features, debug/release differences and tests. Keep shared settings in one place.
- Replace the active CMake calls in `deps/msvc.py` and `platforms/mac/tools/build-dependencies.sh` with reproducible Premake dependency builds or verified pinned packages. Check Windows generator and toolset compatibility with the documented VS2022/ClangCL path. Audit both PlayStation SDK setup scripts before dropping packages. The PS4 SDK path `cmake/orbis-tls.ld` names a linker script. Preserve required linker inputs.
- Prove each replacement from a clean build before retiring the corresponding legacy files. Remove stale instructions and CI dependencies. Add a check for reintroduced CMake invocations and project files. Document unavoidable external SDK requirements explicitly and keep any remaining CMake dependency marked open.
- Keep build logic simple. Use small shared Lua functions and thin platform scripts. Avoid unrelated gameplay changes, mass formatting and duplicate source lists.

## Verification and completion

Run from the repo root on a clean Linux runner with documented dependencies.

```sh
premake5 gmake2
make -C build/host config=debug -j2
build/host/bin/Debug/control-tests
python3 tools/suite.py configure build/tests
premake5 --port=linux gmake2
make -C build/linux config=release -j2
git diff --check
```

Build and run the extended tests listed in the workflow and all tests affected by the migration. Compare the old and new test inventories. Validate a clean build without CMake installed for each project-controlled path. Use fresh output and dependency directories so cached files cannot conceal missing steps.

| Target | Required evidence |
| --- | --- |
| Host and Linux | Passing control and race checks, extended test results and a Linux archive containing the executable |
| Android ARM64 | `premake5 --port=android package`, valid APK with AArch64 `libmain.so` and `libSDL2.so` |
| PS5 | Native Vulkan ZIP with expected payload and assets, plus separate software diagnostic build |
| Windows and Xbox | Generate VS2022 projects, compile and link on Windows, verify Xbox desktop and UWP packaging separately |
| macOS | Build Metal shaders and dependencies, link and validate the app bundle |
| PS4, Switch and Vita | Build with the appropriate SDK, check package contents and run the Vita host tests |

Use hosted CI where available. Mark missing SDKs or hardware as **blocked** and report the specific unverified step. Distinguish project generation, compilation, packaging and on-device testing. Verify artifact names, contents and checksums. Keep proprietary inputs out of logs and artifacts.

## Delivery

Commit and push each independently tested fix directly to `main`. Check the remote tip before pushing and never force-push. Monitor Actions for that exact commit. Fix regressions before proceeding. Keep a short build status table in [ports.md](ports.md) with commands, results, run links and open blockers. Finish with a clean CMake inventory, evidence for every target and links to the latest working artifacts. If interrupted, leave the next failing command and the last verified commit.
