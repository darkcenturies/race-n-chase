# Race'n'Chase changelog

Each section covers one [Open Beta release](https://github.com/darkcenturies/race-n-chase/releases).
The game and updater follow Kalcor’s [SA-MP revision convention](https://github.com/Struptos/sa-mp-archive/tree/ebdc9a94467a51fce69fdd285cf26af9b858b457) independently. Compatible fixes and small additions use revisions such as `1.0-R2` and `1.0-R3`. A major gameplay or content milestone starts a new line such as `1.1`, followed by `1.1-R2`. Only a published player package advances the game revision.

## Unreleased

- Restored the railings and steps above Eddie's garage and on other fire escapes. Kept the black silhouettes on distant models and restored the pump house stair texture.
- Fixed roof textures and lighting on the Beta apartments in Saint Mark's and Hepburn Heights and on the Portland hospital.
- Fixed the sharp fold in the damaged taxi trunk. The dent now leaves the plate and tail lights in place.
- Windows updater 1.1 downloads only changed files when available and shows the download size first. It restores the previous updater if the new window fails to open.
- The new choice at the dam in Story is planned for a later update.

## [1.0-R9](https://github.com/darkcenturies/race-n-chase/releases/tag/open-beta-win64-1.0-R9) — 2026-12-30

- Fixed disappearing roads, holes in streets and sidewalks, and invisible obstacles across Liberty City. Closed gaps along the Harwood and Callahan Point waterfronts and around Bedford Point storefronts and offices.
- Options and its submenus now show the installed version below the Race & Chase logo.
- Story, Demo and Classic now group Graphics Setup, Gameplay, Menus and Cutscenes, Advanced Controls and Mod Loader under **Options → Extras**. Screen resolution, VSync and the frame limit are back in **Display Setup**.
- Fixed missing Classic settings labels and inconsistent capitalization in the keyboard and gamepad action lists.
- Story and Demo now show the E3 GTA III logo during play. It fades out for pager and help messages and returns when they clear.
- Windows updater 1.0.4.6 downloads 450 MB for R9 and updates your existing folder. Saves, settings and custom mods stay in place.

## [1.0-R8](https://github.com/darkcenturies/race-n-chase/releases/tag/open-beta-win64-1.0-R8) — 2026-12-29

- Restored the Bedford Point shopfront and its distant model in Story and Demo. The standalone package had paired the avenue road with an older building, exposing a gap along the pavement and a floating strip of windows.
- The package check now requires the matching road, frontage and bounds. Windows updater 1.0.4.5 applies a 328 KB patch to R6 and R7. Earlier versions get the full download.

## [1.0-R7](https://github.com/darkcenturies/race-n-chase/releases/tag/open-beta-win64-1.0-R7) — 2026-12-29

- Fixed a Direct3D 9 shader mismatch in **E3 Lit Tiles** that could leave shop doors, glass entrances and white tunnel walls invisible. The lighting stays enabled. Map files, collision and the R6 game executable are unchanged.
- Windows updater 1.0.4.4 applies a 290 KB patch to R6. Earlier versions get the full download. A manual R6 update is also available on the release page.

## [1.0-R6](https://github.com/darkcenturies/race-n-chase/releases/tag/open-beta-win64-1.0-R6) — 2026-12-29

- Restored access to Salvatore’s garage for **Salvatore’s Called a Meeting**. The entrance uses the original moving shutter and keeps the Beta mansion and garden.
- Moved the Story ambulance farther into the existing Portland hospital courtyard. The hospital tutorial uses a separate departure point.
- Buildings, bridge sections, streetlights and distant textures load earlier during camera movement and scene changes. Scenery LODs smooths transitions where nearby and distant models share vertices.
- Added world boundary checks and support for custom colour shaders before the HUD. Larger maps, higher model, texture and sector limits, and multiple water and radar grids are optional engine features.
- Windows updater 1.0.4.3 downloads the full R6 package and updates verified installations in place.

## [1.0-R5](https://github.com/darkcenturies/race-n-chase/releases/tag/open-beta-win64-1.0-R5) — 2026-12-28

- Windows updater 1.0.4.2 updates verified copies of 1.0 and R2 in the same folder, even though their downloads are no longer listed. It leaves unverified copies alone. To install from scratch, select an empty folder and click **Install**.
- R5 includes every earlier fix, including the Chinatown building and Trainer input repairs. The Windows updater downloads the full package for this release.
- Loose car doors now swing at the same speed across frame rates and settle at the correct angle when they stop. Replays also show smoother door movement. Adapted from [Hezkore’s GTA III fixes](https://github.com/Hezkore/hez-gta-re3/compare/4b9007403805304b0c8eeb1f87a40b46ac99b9eb...5f84f8d3f1ee1c7a81f82dd0b325726a69c96aaf).

## [1.0-R4](https://github.com/darkcenturies/race-n-chase/releases/tag/open-beta-win64-1.0-R4) — 2026-12-28

- One update ZIP takes 1.0, 1.0-R2 or 1.0-R3 directly to R4. Use the Windows updater or follow the manual instructions inside the R4 update ZIP. The game executable is unchanged.
- The updater uses a compact Windows dialog and keeps the game closed after updating. Download this updater once. It checks for newer versions of itself automatically.
- Removed the optional vehicle physics provider from Open Beta.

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
  [builds directly with CMake](README.md#build-the-engine) without Python.

## 1.0 — 2026-12-27

- First Windows x64 Open Beta release with Classic, the E3 Demo and Beta Story.
- Included the Mod Loader, profile-specific settings and an updater for full releases.

See [credits and third-party notices](THIRD-PARTY-NOTICES.md).
