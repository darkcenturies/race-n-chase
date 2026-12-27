# Race'n'Chase

Race'n'Chase is a modding framework for the classic PC version of *Grand Theft Auto III*. Its first modpack, **Open Beta**, recreates an earlier Liberty City using footage, screenshots and community research.

[Download Open Beta for Windows x64](https://github.com/darkcenturies/race-n-chase/releases/latest/download/Race-n-Chase-Open-Beta-Win64.zip) · [Watch the trailer](https://youtu.be/uPg8pPWMj1I) · [Changelog](CHANGELOG.md)

## Play

Extract the ZIP into a new folder. Choose how you want to play, then select your original GTA III installation when prompted.

- **re3.exe** starts Classic with mods off on a fresh install.
- **Demo** starts the E3 mission.
- **GTA III Beta** starts the Story campaign.

Already playing? Close the game and run the [updater](https://github.com/darkcenturies/race-n-chase/releases/latest/download/Race-n-Chase-Updater.exe). It keeps your saves, settings and custom mods.

[Player guide](mods/open_beta/Read%20Me.txt) · [Features and mod presets](docs/FEATURES.md)

## Build the engine

From the repository folder on Windows, run

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel 4
```

See the [build guide](docs/BUILDING.md) for prerequisites and how to run your build.

## Credits

Built on [Hezkore’s re3][hez] and [x87’s GTA Extended][extended], with [Mod Loader][ml] and its [re3 port][loader].

Special thanks to **Norbi (restoredguy)**, **rebeldavid2010**, and the **re3** and [GTA3D][gta3d] teams.

[Full credits](CREDITS.md) · [Third-party notices](THIRD-PARTY-NOTICES.md)

[hez]: https://github.com/Hezkore/hez-gta-re3
[extended]: https://github.com/x87/gta-extended-2025
[loader]: https://github.com/Cowboy-69/modloader
[ml]: https://github.com/thelink2012/modloader
[gta3d]: https://www.moddb.com/mods/grand-theft-auto-3d/downloads/build-1-back-to-the-streets
