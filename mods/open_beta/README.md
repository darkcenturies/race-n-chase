# Open Beta

Open Beta is an optional pack for [Race'n'Chase](../../README.md). Build the engine alone from the repository root with the default CMake settings. To compile this pack's Windows binaries, use the following commands at the same location.

~~~powershell
cmake --preset open-beta
cmake --build --preset open-beta
~~~

The binaries are under **build/open-beta**. The CMake preset builds the profile launcher into the host and compiles Mod Loader, its eight plugins and the native ASIs. Use **open-beta-qa** in its own build directory for gameplay automation. Keep QA binaries out of player distributions.

- [native](native) contains the ASI sources and provider lists. The matching [host registry](../../src/engine/RncPlugins.inc) lets the engine discover installed modules without a build-time dependency on this pack.
- [modloader](modloader), [mods](mods) and [profiles](profiles) contain the bundled mod definitions and defaults.
- [Packaging](../../docs/OPEN-BETA-BUILD.md) covers licensed inputs, mission generation, player staging and verification. These steps require Python. The engine can be compiled without them.
- [Incremental updates](../../docs/PATCHES.md) use the separate [updater](../../updater).

See [credits](../../CREDITS.md) for the [Hezkore re3](https://github.com/Hezkore/hez-gta-re3) and [GTA Extended](https://github.com/x87/gta-extended-2025) contributions and the full community source list.
