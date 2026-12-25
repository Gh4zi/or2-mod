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

The Premake build targets the native ZIP without FSR. Use `OR2_PS5_FSR=ON bash tools/build_ps5_vulkan.sh` for the optional FSR path (unverified). Packaging a PKG also requires .NET 10. See [PS5 notes](../platforms/ps5/README.md).

## Windows and Xbox

From an x64 Visual Studio 2022 developer prompt with ClangCL, Premake 5 beta 2, Python 3 and MSYS2 make installed, run `python deps/msvc.py windows` or `python deps/msvc.py xbox`. Use `--out` for a custom installation and `--bash` for a nonstandard MSYS2 shell. The script verifies all four pinned downloads and generates the static library solution with `premake5 --msvc-deps vs2022`. Set `OR2_MSVC_DEPS` to the installation directory if using a custom path.

## Console packaging

On Ubuntu 26.04 or WSL, run both PS5 setup commands above before the first build. Use `bash tools/console.sh ps5` for a full build, `ps5 software` for the diagnostic ELF or `ps5 package` to package an existing title with .NET 10. Set `OR2_PS5_TITLE_PATH` or `OR2_PS5_PACKAGE_PATH` for custom paths.

PS4 packaging needs WSL, the Windows .NET runtime and the OpenOrbis Windows package tool. Install build-essential, clang, lld, llvm, ninja-build, curl, pkg-config and python3 before running `bash tools/console.sh ps4`.

On Windows with .NET 10, regenerate platform artwork from the repository root with `dotnet run --project tools/artwork`. Append `-- --background-only` to regenerate only PS5 backgrounds.
