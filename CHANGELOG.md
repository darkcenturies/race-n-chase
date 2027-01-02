# Race'n'Chase changelog

## Unreleased

## 1.1-R4

- Fixed Chaperone getting stuck after parking the limousine by adding the missing stairs at Salvatore's mansion.

## 1.1-R3

- Moved three hidden packages in Bedford Point and Liberty Campus. Existing saves move only uncollected packages.
- Relocated two unique stunt jumps in Belleville Park and Newport.
- Grouped 52 mods into eight categories with individual controls under Advanced.
- Added a Beta prefix to 40 exclusive mod names in Open Beta and Demo.
- Restored the original tyre detail in Open Beta and Demo. Turn on Dark Wheels in Mod Loader to use the darker tyres.
- Integrated the passage at Luigi's club into City & Roads.
- Fixed stray pixels in the setup screen lettering.
- Moved HUD layout, vehicle finishes, lighting and mission settings into modpack data.

## [1.1-R2](https://github.com/darkcenturies/race-n-chase/releases/tag/open-beta-win64-1.1-R2) — 2026-12-31

### Installation and updates

- Setup finds nearby classic GTA III and re3 data folders. It accepts different file versions and reordered model archives when they produce the expected game assets.
- Setup identifies missing, changed or unreadable files and explains how to keep the two game folders separate.
- The GTA III loading bar now shows progress while setup checks your files. Open Beta and Demo show the Open Beta portrait. Retail shows the Race'n'Chase logo.
- Race'n'Chase Updater 1.1-R2 checks the destination before a fresh install. On existing installs it replaces `re3.exe` with `rnc.exe` and updates the supplied shortcuts in place.

### Liberty City

- Fixed a conflict that mixed two versions of Torrington Police Headquarters. The tower, canal walls, ramps and collision now load together in Open Beta and Demo.

### Weapons

- Restored aiming reticles and added distinct HUD icons for the Magnum and Minigun.
- Corrected the Magnum reload pose and added muzzle flash, smoke and shell casings to the Minigun.

## [1.1](https://github.com/darkcenturies/race-n-chase/releases/tag/open-beta-win64-1.1) — 2026-12-30

This release brings together the changes from 1.0-R2 through 1.0-R9 and 1.1-RC1, plus new fixes for Portland and the Demo shortcut.

Alex Moreau has returned to the Open Beta team, and FulGer has officially joined. Both are listed in the Story ending and the game credits.

### Liberty City

- Closed the hole beside Portland’s basketball courts in Story and Demo. Fixed the court surfaces, markings and hoops, reconnected the path to the sidewalk, removed a raised strip of grass and leveled the ground around the benches.
- Matched the red brick towers near the Portland Pay ’n’ Spray to the neighboring grey buildings, including their windows and distant lighting.
- Fixed disappearing roads, gaps in streets and sidewalks, and invisible obstacles across Liberty City, including the Harwood and Callahan Point waterfronts and Bedford Point.
- Restored the Chinatown wall behind the fire escapes and the Bedford Point storefront. The buildings, distant models and collision now line up. The package checks that the Bedford Point road, building and bounds match.
- Restored shop doors, glass entrances and white tunnel walls that could disappear with **E3 Lit Tiles** on Direct3D 9.
- Restored detailed fire escapes up close, including above Eddie’s garage. Distant railings keep their black silhouettes. Corrected roof textures and lighting in Saint Mark’s, Hepburn Heights and at Portland Hospital.
- Buildings, bridges, streetlights and distant textures load earlier during camera moves and scene changes. **Scenery LODs** smooths the transition between nearby and distant models that share vertices.

### Missions and vehicles

- Restored the moving garage shutter in **Salvatore’s Called a Meeting** while keeping the Beta mansion and garden.
- Moved the Story ambulance farther into the Portland hospital courtyard. The hospital tutorial uses a separate departure point.
- Fixed the crease in damaged taxi trunks that bent the plate and tail lights.
- Loose car doors now swing consistently across frame rates, settle at the correct angle and move more smoothly in replays. Adapted from [Hezkore’s GTA III fixes](https://github.com/Hezkore/hez-gta-re3/compare/4b9007403805304b0c8eeb1f87a40b46ac99b9eb...5f84f8d3f1ee1c7a81f82dd0b325726a69c96aaf).

### Menus and controls

- The Demo shortcut starts the delivery mission directly and skips a second two-second wait. Story still opens the main menu. Both modes keep your shared mod selections.
- Player Setup leaves dates blank for bundled skins. Imported skins keep their file dates.
- **Options** and its submenus show the installed version below the Race & Chase logo.
- **Options → Extras** groups Graphics Setup, Gameplay, Menus and Cutscenes, Advanced Controls and Mod Loader in Story, Demo and Classic. Resolution, VSync and the frame limit are in **Display Setup**.
- Restored Classic’s missing settings labels and original draw distance and population defaults. The sliders still allow higher values. Standardized capitalization in the keyboard and gamepad action lists.
- The E3 GTA III logo in Story and Demo fades out for pager and help messages and returns when they clear.
- Fixed lost input and trouble quitting after switching Trainer off and back on in Mod Loader.

### Windows updates

- **Race'n'Chase Updater 1.1** shows the download size and fetches only new and changed files when the server supports it. Release candidates are optional. Players on 1.1-RC1 can update to 1.1 with that setting on or off.
- Verified installations update in place, including the original 1.0 and R2 releases. The updater preserves saves, settings and custom mods, checks for conflicts and skips unnecessary warnings about old bundled mods.
- The compact updater checks for its own updates and leaves the game closed afterward. It leaves unverified copies alone and only starts a fresh installation in an empty folder you select.
- Added cumulative manual updates for supported versions. Removed an unrelated graphics add-on, its settings and the optional vehicle physics provider from Open Beta.

### Engine and modding

- The first launch prepares radio audio alongside maps and sound effects. Game updates skip redundant checks of files from the previous build.
- Separated the engine, Open Beta pack and updater. The native engine builds directly with CMake without Python.
- Added world boundary checks and support for custom colour shaders before the HUD. Modders can enable larger maps, higher model, texture and sector limits, and multiple water and radar grids.
- Batched Direct3D 9 light sprites and reduced repeated work when checking visibility, shadows, pickups and shaders.

## [1.1-RC1](https://github.com/darkcenturies/race-n-chase/releases/tag/open-beta-win64-1.1-RC1) — 2026-12-30

- Restored detailed fire escapes up close, including above Eddie’s garage. Distant railings keep their black silhouettes.
- Fixed roof textures and lighting in Saint Mark’s, Hepburn Heights and at Portland Hospital.
- Fixed the sharp crease in damaged taxi trunks that bent the plate and tail lights.
- Restored Classic’s original draw distance and population defaults. The sliders still let you increase them.
- Race'n'Chase Updater 1.1 shows the download size and fetches only changed files when the server supports it.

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
