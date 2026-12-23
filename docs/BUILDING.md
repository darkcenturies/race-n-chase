# Building Race'n'Chase

The engine comes from [Hezkore’s re3](https://github.com/Hezkore/hez-gta-re3), [x87’s GTA Extended](https://github.com/x87/gta-extended-2025), two librw revisions and [Cowboy-69’s Mod Loader](https://github.com/Cowboy-69/modloader). The [credits](../CREDITS.md) identify the contributors. We keep the integration code and patches in Git. Preparation downloads the [pinned sources](../config/dependencies.json), checks their SHA-256 values, merges the two engine branches and creates the Visual Studio projects through CMake.

## Windows x64

Use a short checkout path, Windows Git, Python 3.11 or newer, Visual Studio with MSVC x64 and a Windows SDK, CMake on PATH and .NET Framework 4 with the 64-bit C# compiler. Tested with Visual Studio 2026 Build Tools, CMake 4.3 and Python 3.11. The source build does not need a Collection checkout or game data.

From the repository root in PowerShell, run

```powershell
python -B prepare.py --compile
python -B missions.py
python -B -m unittest discover -s tests
```

- **prepare.py** generates the editable engine and loader under **build/source** and compiles **build/engine/src/Release/re3.exe**, **ModLoaderMenu.dll** and the loader under **build/modloader/bin/Release**. Omit **--compile** for source preparation only. To select a toolchain, add **--generator "Visual Studio 18 2026"**. Preparation requires a fresh output directory to avoid overwriting your edits. Use **--work build2** to start a new one.
- **missions.py** compiles the E3 mission from the pinned freeroam template. Add **--game "C:\Games\GTA III"** to generate Marty’s payphone and Paramedic changes from a supported original PC script. The tool writes to **build/modloader** and checks every output against the 1.0 manifest. Pass the same **--work** used in preparation.
- **tests** runs the native and managed profile checks. Set **OPEN_BETA_ROOT** to an extracted 1.0 package for the Claude model test. The asset-dependent test reports a skip when its inputs are absent.

For incremental builds of generated sources use

```powershell
cmake --build build/engine --config Release --parallel 4
cmake --build build/modloader --config Release --parallel 4
```

Edit [native services](../src), [profile code and engine patches](../tools/collection), [mission generators](../tools/editions), [mod registrations](../modloader) and the [preset](../profiles/Beta.ini) here for changes that should survive regeneration. The shader sources accompany the checked-in shader arrays. Editing HLSL alone does not regenerate those arrays. Shared engine hooks for other Collection titles remain in the source. Those games are outside this package.

## Shared mod selection in the source build

Both Open Beta shortcuts resolve the same Story mod list, loader priorities, trainer settings and outfit folders. Existing installations use Story’s previous choices, including Manual Reload. The next edit writes Manual Reload to the shared parent. The shortcut determines which mission script to stage and keeps a separate save directory. Campaign jobs require the campaign script.

The [source preset](../profiles/Beta.ini) requires the updated host. Keep it out of older installations. Set **OPEN_BETA_ROOT** to a clean extracted package to exercise both menu paths, the 35 switches in both directions and the mission overlay with real assets in a temporary test profile. The managed tests do not launch the game. See [current verification limits](QA.md).

## Windows icon and menu defaults

Source preparation copies [the game icon](../assets/race-n-chase.ico) into the integrated engine’s Windows resources. The source preset leaves Beta Menu Colours off and retains the overlay in KnownFolders so players can enable it in Modifications.

## Standalone Windows package

**Release on hold.** The current engine was [quarantined during setup](QA.md#standalone-build-on-hold). The builder rejects it before opening the input archive. The following instructions document the workflow for a future reviewed build.

Run the following on clean merged main with the December 23 private tester, a clean classic PC installation and [the pinned dr_flac header](https://github.com/mackron/dr_libs/blob/dfbebc36e7a17a0f9511798c1bd77d96f0e74413/dr_flac.h). Install FFmpeg on PATH for the lossless PCM round trip and MSVC x64 for the decoder. No Collection checkout is needed. Use fresh output paths outside the game.

```powershell
python -B -m standalone.build $tester $game $header $folder $zip
```

The [builder](../standalone/build.py) pins the input ZIP and player separately. Its [recipe generator](../standalone/recipes.py) adapts the [earlier portable exporter](https://github.com/darkcenturies/race-n-chase-collection/pull/565) to this tester. It stores differences against the clean PC game, removes duplicates and encodes the three radio tracks losslessly. Changes to each mod travel with that folder. The original game is read-only. Defender checks the player, launcher and decoder. Keep the ZIP, SHA-256 sidecar and per-file manifest together for review.

The only top-level directory is **modloader**. Each of the 46 bundled mods has one folder there. The engine, required libraries, plugins and engine resources live in **modloader/.data**. The root **gta3.exe** is a launcher with the Claude icon. It starts the unmodified tester player using a private working layout in **%LOCALAPPDATA%/Race-n-Chase/Open Beta**. The player still requires internal profile and asset paths there. The first launch initializes settings from **modloader/modloader.ini**. It also resolves icons for the local Windows shortcuts. Add loose mods under modloader and use the game menu to enable or disable bundled features.

The two Beta modes retain the tester’s distinct mission sets. Cartel Summer D, Canopy Shadows and Petrol Advertising require a restart. The player’s all-live check reports failure for a restart-only switch even when its preference changes and restores. Verify the mode-specific results and the clean game separately. Keep the output private under [the release checklist](../PUBLISHING.md).

## Legacy three-shortcut package

The private candidate keeps the original executable and its two profile sections. It disables Beta Menu Colours by removing just that entry from the enabled list. The overlay remains available. The three shortcuts use the bundled Claude icon independently of the executable’s embedded artwork. A replacement player needs security clearance, complete runtime checks and a new release lock before packaging.

A compiled engine alone does not supply game data, runtime resources, the trainer or all Open Beta art and audio. The private candidate uses the exact previously tested player. With the verified original two-shortcut package, run

```powershell
python -B package.py original-pair.zip Race-n-Chase-Open-Beta-1.0-win64.zip
python -B verify.py --candidate Race-n-Chase-Open-Beta-1.0-win64.zip
```

The packager verifies the input, scans the staged executable with Microsoft Defender, builds three relative links, replaces the player notes, checks the output and writes a SHA-256 sidecar. The verifier checks the candidate preset hash, bundled icon, setup script, shortcut fields and remaining payload against the reviewed inputs.

After extraction, run **Set up shortcuts.cmd** once. Windows Explorer needs an absolute path for the icon. The script updates only the target and icon of the three shortcuts in the extracted folder. Run it again after moving the folder. The ZIP itself contains relative paths for the icon and runtime.

The base shortcut uses the embedded Story entry point with **--stock**, which bypasses discovery, selects no mods and writes saves under **profiles/Clean re3/classic/userfiles**. The clean profile runs the engine in a separate session. Do not select the desktop Collection’s Clean re3 profile directly in this standalone package.

Maintainers with private inputs can instead run [build.ps1](../build.ps1) with the locked Collection worktree, Workshop revision, reviewed installation, approved player, x64 VC runtime and notices. This route first validates the two-profile source inventory. The [private build guide](https://github.com/darkcenturies/race-n-chase-collection/blob/979c4bb5a9087632580b8af40d0e903d92be00c3/docs/OPEN-BETA.md) documents the verification environment. A new compilation needs its own review before replacing the pinned executable.

```powershell
./build.ps1 -Source $source -Collection $install -Player $player -OutputZip $zip -Runtime $crt -Notices $notices -CheckOnly
```

Omit **-CheckOnly** to package. For the original locked pair, run **python -B verify.py original-pair.zip**. Use **--session** only with an isolated extraction exercised by the full live verifier and the reviewed base data. See [QA](QA.md) and [release requirements](../PUBLISHING.md).
