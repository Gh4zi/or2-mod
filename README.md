# OR2-Mod

OR2-Mod is a cross-platform C++ client for *OutRun 2006: Coast 2 Coast*. The ports share game logic, rendering code and input handling. Each platform has its own build and installation guide.

## Getting started

Use your own Steam installation, including the original `OR2006C2C.EXE`. No retail game files are included.

### Desktop

- [Linux](platforms/linux/README.md)
- [macOS](platforms/mac/README.md)
- [Windows](platforms/windows/README.md)

### Consoles and handhelds

- [Android ARM64](platforms/android/README.md) (experimental)
- [Nintendo Switch](platforms/switch/README.md)
- [PlayStation 4](platforms/ps4/README.md)
- [PlayStation 5](platforms/ps5/README.md)
- [PlayStation Vita](platforms/vita/README.md)
- [Xbox One and Series X|S](platforms/xbox/README.md)

Build requirements and feature support vary by platform. See the [platform guide](docs/ports.md) for optional assets and settings and [build dependencies](deps/README.md) for toolchain setup.

## Development

Use Premake 5 beta 2 from the repository root. Install the dependencies in the platform guide before generating projects.

- Linux — `premake5 --port=linux gmake2`, then `make -C build/linux config=release`.
- Windows — `premake5 --port=windows vs2022`. Build the Release configuration with ClangCL.
- Android, macOS and consoles — `premake5 --port=NAME package`. Use the [target names and SDK guides](docs/ports.md#building).

Premake generates the client and [extended Linux test projects](docs/ports.md#extended-linux-regression-suite). Platform SDK tools handle packaging.

Run the host checks on Linux.

```sh
premake5 gmake2
make -C build/host config=debug -j4
build/host/bin/Debug/control-tests
```

## Source

- [client/component](src/client/component) — input, rendering and enhancements
- [client/game](src/client/game) — driving, race logic, frontend and game data
- [client/loader](src/client/loader) — startup and the game host
- [common](src/common) — system services and shared runtime helpers

## Credits

- **r4dius** — Original OutRun 2 decompilation and ports
- **dmillerzx** — Android build configuration and Coast 2 Coast fixes
- **emoose** — OutRun2006Tweaks

## Notices

See [third-party notices](docs/THIRD_PARTY_NOTICES.md) for dependency licenses and acknowledgments.

OutRun is a Sega trademark. This project is independent of Sega and Sumo Digital.

## Decompilation progress

### Historical matching progress

**5,011 / 7,338 functions** (68.29%) · **621,616 / 1,599,953 bytes** (38.85%)

[![Historical matching progress](tools/matching/data/tracker/map.svg)](tools/matching/data/tracker/map.svg)

### Strict Steam progress

<!-- steam-progress -->

**764 / 7,339 functions** (10.41%) · **29,857 / 1,599,953 bytes** (1.87%)

[![Steam matching progress](tools/matching/data/exact/map.svg?v=018fe8ddb984)](tools/matching/data/exact/map.svg)

VC71 build [`018fe8dd`](https://github.com/Gh4zi/or2-mod/commit/018fe8ddb98401bae6d59e865e5273c497b35be0) · [Strict results](tools/matching/data/exact/README.md) · [Function inventory](tools/matching/data/exact/functions.csv) · [ByteMatch](https://bytematch.dev/Gh4zi/or2-mod)

<!-- /steam-progress -->

The strict map counts exact byte matches. The [historical baseline](tools/matching/data/PROGRESS.md) includes relocation-aware comparisons and library matches. The two measurements overlap.

Platform fixes and gameplay tests are tracked separately.
