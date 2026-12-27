# Race'n'Chase changelog

Each section covers one [Open Beta release](https://github.com/darkcenturies/race-n-chase/releases).
Compatible updates use [revision numbers](docs/PATCHES.md#release-numbers).

## [1.0-R3](https://github.com/darkcenturies/race-n-chase/releases/tag/open-beta-win64-1.0-R3) — 2026-12-27

- Removed an unrelated graphics add-on and its settings from the Open Beta download.
- Added direct updates from 1.0 and 1.0-R2. Download the latest updater once.
  Both earlier downloads have been withdrawn. The game executable is unchanged.

## 1.0-R2 — 2026-12-27

### Open Beta

- Restored the missing wall behind the Chinatown fire escapes in Demo and Beta Story.
  The building, distant model and collision now come from the same Classic installation.
- Fixed a loss of input when turning Trainer off in Mod Loader. The game can
  now close normally after switching Trainer off and back on. This update
  replaces the Trainer module and keeps the original 1.0 game executable.
- Added smaller patch downloads for matching installations. Players on 1.0 need
  to download the new updater once. The full ZIP remains available for new installs.
- Removed misleading review notices for old bundled mod folders. The updater
  still checks for conflicts with custom files and preserves saves and settings.

### Building from source

- Separated the engine, Open Beta pack and updater. The native engine now
  [builds directly with CMake](docs/BUILDING.md) without Python.

## 1.0 — 2026-12-27

- First Windows x64 Open Beta release with Classic, the E3 Demo and Beta Story.
- Included the Mod Loader, profile-specific settings and an updater for full releases.

See [credits and upstream projects](CREDITS.md) and [third-party notices](THIRD-PARTY-NOTICES.md).
