# OR2-Mod · PC decompilation

This branch reconstructs the original Steam x86 code for *OutRun 2006: Coast 2 Coast*.
For playable builds and platform development see [main](https://github.com/Gh4zi/or2-mod/tree/main).

## Decompilation progress

[![Steam PC byte matching by region on decomp](https://raw.githubusercontent.com/Gh4zi/or2-mod/decomp/tools/matching/data/tracker/map.svg)](https://bytematch.dev/Gh4zi/or2-mod)

[ByteMatch](https://bytematch.dev/Gh4zi/or2-mod) · [Measured totals](https://github.com/Gh4zi/or2-mod/blob/decomp/tools/matching/data/PROGRESS.md) · [Function status](https://github.com/Gh4zi/or2-mod/blob/decomp/tools/matching/data/tracker/functions.csv) · [Largest game functions first](https://github.com/Gh4zi/or2-mod/blob/decomp/tools/matching/data/tracker/remaining.csv) · [ByteMatch report](https://github.com/Gh4zi/or2-mod/blob/decomp/tools/matching/data/tracker/report.json)

The map follows the latest recorded Steam PC measurements on `decomp`. Unknown addresses await individual verification. Library matches count toward coverage. Platform fixes and gameplay tests are tracked separately.

## Source

- [Recovered game code](src/client/game) and [driving routines](src/client/game/driving)
- [Client loader](src/client/loader), [components](src/client/component) and [shared code](src/common)
- [Byte-matching sources](tools/matching/data/src) and [verification tools](tools/matching)
- [PC oracle](tools/oracle) and [regression tests](tools/tests)

## Working on a function

1. Pick a virtual address in the [function map](docs/decomp/FUNCTION_MAP.md) or [work list](tools/matching/data/tracker/remaining.csv).
2. Edit the corresponding module under [data/src](tools/matching/data/src). Shared declarations live in [data/include](tools/matching/data/include).
3. Use the [compiler setup](tools/matching/data/README.md) and run the full comparison from the repository root.

```sh
python tools/matching/mtool.py diff
python tools/matching/tracker.py verify
```

Keep the reference executable and VC7.1 toolchain local. Only verified matches count toward byte coverage.
See the [tracking guide](tools/matching/TRACKING.md) for CI and the [verification history](docs/decomp/PROGRESS.md) for previous batches.

## Behaviour checks

[Unicorn comparisons](tools/matching/unicorn/README.md) exercise recovered code against the PC reference.
The original driving tests and their source dependencies are in this branch. Use [main](https://github.com/Gh4zi/or2-mod/tree/main) for platform packaging.

## Credits

- r4dius — original decompilation and ports
- dmillerzx — Android configuration and Coast 2 Coast fixes

[Third-party notices](docs/THIRD_PARTY_NOTICES.md). OutRun is a Sega trademark. This project is independent of Sega and Sumo Digital.
