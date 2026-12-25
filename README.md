# OR2-Mod

A C++ client for OutRun 2006: Coast 2 Coast. The first target is a native PS5 build with Vulkan and DualSense input.

Bring your own Steam installation, including the original `OR2006C2C.EXE`. The repository contains no retail game files.

## Getting started

- [PS5 installation and game folder layout](ps5/README.md)
- [Build dependencies](deps/README.md)
- [Other platforms, optional assets and settings](docs/ports.md)

## Development

Generate the host workspace with Premake 5 beta 2 on Linux.

```sh
premake5 gmake2
make -C build/host config=debug -j4
build/host/bin/Debug/control-tests
```

The host build runs control checks when you invoke the test binary and compiles the Coast 2 Coast fixes from [PR #23](https://github.com/r4dius/outrun2-decomp/pull/23). It does not launch the game.

## Source layout

| Directory | Responsibility |
| --- | --- |
| [src/client](src/client) | Client components, input adapters and control logic |
| [src/platform](src/platform) | Shared race simulation, frontend and networking |
| [src/render](src/render) | Renderer and graphics backends |
| [build_scripts](build_scripts) | Premake project definitions |
| [ps5](ps5) | Console integration, packaging resources and platform tests |
| [tests](tests) | Regression tests |

## Upstream

Based on [r4dius/outrun2-decomp](https://github.com/r4dius/outrun2-decomp) by **r4dius** and contributors. See [third-party notices](THIRD_PARTY_NOTICES.md) for dependencies and upstream acknowledgments.

OutRun is a Sega trademark. This project is independent of Sega and Sumo Digital.
