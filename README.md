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

### Saved matching progress

**68.29% of functions matched** · [ByteMatch displays 38.85% by code size](https://bytematch.dev/Gh4zi/or2-mod)

[![Saved function coverage and strict build results](https://raw.githubusercontent.com/Gh4zi/or2-mod/decomp/tools/matching/data/tracker/map.svg?v=saved-b53bf388)](https://github.com/Gh4zi/or2-mod/blob/decomp/tools/matching/data/tracker/map.svg)

| Region | Matched functions | Matched code bytes |
|---|---:|---:|
| **Total** | **5,011 / 7,338 (68.29%)** | **621,616 / 1,599,953 (38.85%)** |
| Game | 3,668 / 4,908 (74.74%) | 486,877 / 1,132,862 (42.98%) |
| Demonware | 1,017 / 1,379 (73.75%) | 87,484 / 228,470 (38.29%) |
| CRT | 326 / 874 (37.30%) | 47,255 / 83,122 (56.85%) |
| DXErr | 0 / 14 | 0 / 76,890 |
| Vorbis | 0 / 151 | 0 / 69,414 |
| zlib | 0 / 12 | 0 / 9,195 |

This historical baseline includes relocation-aware comparisons and library matches. The saved game and Demonware totals lack individual address records. [Report history](https://github.com/Gh4zi/or2-mod/commits/decomp/tools/matching/data/PROGRESS.md) tracks revisions.

### Raw byte comparison by build

The strict build columns show exact matches for the build named in its header. Its inventory can differ from the saved baseline. The two measurements overlap and cannot be added together.

[Open full-size GitHub map](https://github.com/Gh4zi/or2-mod/blob/decomp/tools/matching/data/tracker/map.svg)

[Measured totals](https://github.com/Gh4zi/or2-mod/blob/decomp/tools/matching/data/PROGRESS.md) · [Function status](https://github.com/Gh4zi/or2-mod/blob/decomp/tools/matching/data/tracker/functions.csv) · [Largest game functions first](https://github.com/Gh4zi/or2-mod/blob/decomp/tools/matching/data/tracker/remaining.csv) · [ByteMatch report](https://github.com/Gh4zi/or2-mod/blob/decomp/tools/matching/data/tracker/report.json)

Platform fixes and gameplay tests are tracked separately.
