# OR2-Mod

OR2-Mod is a cross-platform C++ client for *OutRun 2006: Coast 2 Coast*. The ports share game logic, rendering code and input handling. Each platform has its own build and installation guide.

## Getting started

Use your own Steam installation, including the original `OR2006C2C.EXE`. No retail game files are included.

### Desktop

- [Linux](platforms/linux/README.md)
- [macOS](platforms/mac/README.md)
- [Windows](platforms/windows/README.md)

### Consoles and handhelds

- [Nintendo Switch](platforms/switch/README.md)
- [PlayStation 4](platforms/ps4/README.md)
- [PlayStation 5](platforms/ps5/README.md)
- [PlayStation Vita](platforms/vita/README.md)
- [Xbox One and Series X|S](platforms/xbox/README.md)

Build requirements and feature support vary by platform. See the [platform guide](docs/ports.md) for optional assets and settings and [build dependencies](deps/README.md) for toolchain setup.

## Development

Generate the host workspace with Premake 5 beta 2 on Linux.

```sh
premake5 gmake2
make -C build/host config=debug -j4
build/host/bin/Debug/control-tests
```

The host tests check controls and compile the Coast 2 Coast race fixes without launching the game.

## Source layout

| Directory | Responsibility |
| --- | --- |
| [src/client](src/client) | Client components, input adapters and control logic |
| [src/platform](src/platform) | Shared race simulation, frontend and networking |
| [src/render](src/render) | Renderer and graphics backends |
| [build_scripts](build_scripts) | Premake project definitions |
| [platforms](platforms) | Platform integration, packaging resources and platform tests |
| [tests](tests) | Regression tests |

## Credits

- **r4dius** — Original OutRun 2 decompilation and ports
- **dmillerzx** — Coast 2 Coast fixes
- **emoose** — OutRun2006Tweaks

## Notices

See [third-party notices](THIRD_PARTY_NOTICES.md) for dependency licenses and acknowledgments.

OutRun is a Sega trademark. This project is independent of Sega and Sumo Digital.
