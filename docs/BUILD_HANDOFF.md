# OR2-Mod build verification

Use [Premake 5 beta 2](../README.md#development) and the [platform guide](ports.md).
Project recipes live in `premake5.lua` and `tools/premake`. Run
`python3 tools/check_build_system.py` to catch legacy recipes or invocations.
The PS4 SDK supplies a linker script in its own cmake directory.

The [workflow](../.github/workflows/or2.yml) checks project generation separately
from native compilation. Verify the host tests and each client job on the
current commit before relying on an artifact. Windows, Xbox, macOS, Switch and
PS4 still require separate SDK builds. Test packages on hardware before release.

CI caches the pinned Premake executable and keeps compiler caches separate
for host, Linux, Android and Vita. For local Android or Vita builds set
`OR2_CXX_LAUNCHER=ccache`. Use `OR2_BUILD_JOBS` to limit parallel compiles.
After changing SDKs or compiler options, start with a clean target build directory.

Keep decompilation work separate on the decomp branch.
