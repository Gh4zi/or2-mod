# Build dependencies

Use Premake 5.0.0-beta2, GNU Make, Python 3 and a C++17 compiler for host checks.
No Git submodules are needed. Keep downloaded SDKs outside Git.

## PS5 Vulkan

Run from the repository root in Ubuntu 26.04 or WSL. The two setup scripts install system packages and fetch the pinned PS5 payload SDK v0.43, PacBrew v0.40.2 and Mesa/RADV dependencies.

```sh
bash tools/setup_ps5_sdk.sh --dependencies
bash tools/setup_ps5_vulkan.sh --dependencies
bash tools/build_ps5_vulkan.sh
```

The Premake build targets the native ZIP without FSR. The original build remains available with `OR2_BUILD_SYSTEM=cmake OR2_PS5_FSR=ON bash tools/build_ps5_vulkan.sh`. Packaging a PKG also requires .NET 10. See [PS5 notes](../ps5/README.md).
