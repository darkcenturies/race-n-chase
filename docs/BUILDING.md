# Building Race'n'Chase

The engine comes from [Hezkore’s re3](https://github.com/Hezkore/hez-gta-re3), [x87’s GTA Extended](https://github.com/x87/gta-extended-2025), two librw revisions and [Cowboy-69’s Mod Loader](https://github.com/Cowboy-69/modloader). The [credits](../CREDITS.md) identify the contributors. We keep the integration code and patches in Git. CMake downloads the [pinned sources](../config/dependencies.json), verifies their SHA-256 values and applies the integration patches in the build directory.

## Native engine on Windows x64

Install Visual Studio with Desktop development with C++, a Windows SDK, Windows Git and CMake 3.21 or later. Run the following in a Developer PowerShell with CMake and Git on PATH, from a short checkout path.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel 4
```

This builds the D3D9 player with OpenAL. It fetches the two engine branches, librw and two pinned CC0 thunder clips. No game installation, Python, C# compiler, profile manager or Open Beta content is needed. The first configure requires internet access unless you supply a populated cache with `-DRNC_CACHE_DIR=C:/path/to/cache`. A changed cache file fails validation.

For a local test, use a disposable copy of your own supported GTA III PC game folder. Copy **re3.exe**, **OpenAL32.dll** and **libmpg123-0.dll** from **build/engine/src/Release** beside the game's data folders. Launch **re3.exe**. Keep retail files and personal saves intact. A build folder on its own contains no game data.

Configure a separate output directory for each combination of switches. To add just the loader, use `cmake -S . -B build/loader -A x64 -DRNC_BUILD_MODLOADER=ON`, then build that directory. Its DLLs and ASI go to **build/loader/modloader/bin/Release**. Enabling **RNC_BUILD_MODS** compiles the optional ASI providers. **RNC_WITH_LAUNCHER** embeds the .NET Framework 4 profile launcher. **RNC_QA** requires the launcher and adds the automated test controller.

## Open Beta targets

```powershell
cmake --preset open-beta
cmake --build --preset open-beta
```

The **open-beta** preset builds the managed player, loader, eight loader plugins and 40 native mods. The **open-beta-qa** preset builds an isolated test variant in another directory. Both use the same CMake targets. The preset builds binaries only. For a verified pack with its private content, use the [packaging workflow](OPEN-BETA-BUILD.md) and its fresh work directories. Python 3.11+ is used for packaging, mission generation and regression tests.

## Editing the source

Edit tracked files in [src](../src) and [mods/open_beta](../mods/open_beta). Each subsystem's **sources.txt** maps a pinned archive or repository file to its build path. Changes to upstream files are in the adjacent **upstream.patch**. The loader fallback applies even to the plain engine. Generated **source**, **overlay** and **deps** trees under the build directory can be regenerated. Keep edits out of them. Rebuild with the same `cmake --build` command.

The [profile code](../tools/collection), [mission generators](../tools/editions), [mod registrations](../mods/open_beta/modloader) and [preset](../mods/open_beta/profiles/Beta.ini) support the packaged release. Changes to HLSL require regenerating the associated arrays. Run `python -B -m unittest discover -s tests` for regression tests. The original source-assembly tools remain available for earlier revisions and integration comparisons.

## Shared mod selection in the source build

Both Open Beta shortcuts resolve the same Story mod list, loader priorities, trainer settings and outfit folders. Existing installations use Story’s previous choices, including Manual Reload. The next edit writes Manual Reload to the shared parent. The shortcut determines which mission script to stage and keeps a separate save directory. Campaign jobs require the campaign script.

The [source preset](../mods/open_beta/profiles/Beta.ini) requires the updated host. Keep it out of older installations. Set **OPEN_BETA_ROOT** to a clean extracted package to exercise both menu paths, the 35 switches in both directions and the mission overlay with real assets in a temporary test profile. For the 53-row standalone preset point **OPEN_BETA_ROOT** at the expanded test data inside **.test** and set **OPEN_BETA_COMPLETE=1**. The managed tests do not launch the game. See [current verification limits](QA.md).

## Windows icon and menu defaults

Source preparation copies [the game icon](../assets/race-n-chase.ico) into the integrated engine’s Windows resources. The source preset leaves Beta Menu Colours off and retains the overlay in KnownFolders so players can enable it in Modifications.

## Standalone Windows package

The default target is the player. For disposable automation, use a separate
fresh work directory, pass `--qa` to both `mods.open_beta.source` and
`mods.open_beta.build`, and name the scratch archive `qa.zip`. Only this target
accepts the campaign smoke test below. Keep the matching player PDB for CLEO
Redux. See [the two-target workflow](OPEN-BETA-BUILD.md#acceptance-and-distribution).

The December 23 tester [remains on hold](QA.md#standalone-build-on-hold). Its ZIP and player are excluded from this workflow. Build a private candidate on clean, fetched main with the locked 1.0 asset archive, a clean classic PC installation and [the pinned dr_flac header](https://github.com/mackron/dr_libs/blob/dfbebc36e7a17a0f9511798c1bd77d96f0e74413/dr_flac.h). Install FFmpeg on PATH and use fresh output paths outside the game.

```powershell
New-Item -ItemType Directory -Path "$work/cache" -Force
Copy-Item -LiteralPath $title -Destination "$work/cache/title.ppm"
python -B -m mods.open_beta.source --work $work
python -B -m tools.open_beta.missions --work $work --game $game
python -B -m mods.open_beta.build $assets $game $header $folder $zip --source-work $work --collection $collection
```

If the local Collection predates the airflow update, append `--pixel-module $pixel` to the build command. Set `$pixel` to the reviewed `PixelGFX.val`. Both input paths require the same pinned SHA-256.

Use the private Collection installation for **$collection** and the [pinned title artwork](https://github.com/darkcenturies/race-n-chase-collection/blob/3c7a9792f67939570727e1d81ccf19ae400cb992/assets/editions/iii-beta/magazine/title.ppm) for **$title**. The private builder requires the generated magazine title. Ordinary source builds without the artwork omit that replacement. The [supplement](../mods/open_beta/additions.json) names the 148 permitted model and texture inputs and pins each hash. [PixelGFX staging](../mods/open_beta/pixel.py) checks the module and settings against pinned hashes. The Collection executable and profiles are excluded.

[Source preparation](../mods/open_beta/source.py) compiles the game, Mod Loader and eight plugins and records their hashes and source revision in **compiled.json**. Keep this local record with the ZIP, SHA-256 sidecar and per-file manifest. The [packager](../mods/open_beta/build.py) requires the host, the loader and its eight plugins, and all 40 ASIs. It uses the repository preset and reads mod assets, the trainer and required runtime libraries from the locked archive. It checks Defender Antivirus and real-time protection before and after each scan, scans the complete staging folder and compares its contents before ZIP creation. A passing build is only a private candidate. Follow the [release checklist](../PUBLISHING.md) and stop on any detection.

### Windows updater

Build the separate Windows x64 app from the repository root with the .NET Framework compiler.

~~~powershell
.\updater\build.ps1 -OutputDirectory "$env:TEMP\Race-n-Chase-Updater"
python -B -m unittest discover -s tests -p "test*update*.py"
~~~

Distribute `Race-n-Chase-Updater.exe` separately from the player ZIP. It checks [GitHub Releases](https://github.com/darkcenturies/race-n-chase/releases) automatically on launch and skips drafts. Private releases require a signed-in GitHub CLI account with read access. The updater checks the remembered game folder, its own directory and `%USERPROFILE%\Games\Race-n-Chase` before prompting for a folder. **Settings** lets players change folders or opt into pre-releases.

Attach the player ZIP and the Windows updater to an approved release. Include verified [patch archives](PATCHES.md) when available.

- `Race-n-Chase-Open-Beta-Win64.zip`
- `Race-n-Chase-Updater.exe`

An optional version suffix such as `-v1.1` follows `Win64`. Keep the build sidecars locally. Include a plain line `Manifest SHA-256: <64 hex digits>` in the release notes using the `engine/manifest.json` entry in the local per-file manifest. The updater uses that hash to compare an existing installation without downloading the ZIP. It verifies the complete download against GitHub’s ZIP digest, then checks the inventory and every file before installing. Older releases with both verification sidecars remain supported.

**Update only** leaves the game closed. **Update & play Story** starts the updated player with `--story` after verification. Both actions require review of any warnings. A recognized, unchanged installation can update in place. Older formats and unrecognized installations use a new sibling folder.

### Standalone startup

The black logo bar tracks completed setup phases. Within the library, asset and mod phases it counts processed entries when available. It makes no prediction about time remaining. In an isolated verification run, set `RNC_VERIFY_LOADING=1` to capture each phase and the renderer handoff with the same drawing routine. Each `verify-startup-*.bmp` is created once in the current working directory, which changes to the profile cache during startup. Use an empty test location for fresh evidence.

The root **re3.exe** is the source-built game. **modloader.asi**, **OpenAL32.dll** and **libmpg123-0.dll** sit beside it, matching the Collection layout. First-launch setup and the reconstruction recipes live in the executable and **engine**. The engine is linked with the static Visual C++ runtime, so the package does not ship the VC runtime DLLs.

Use the updater supplied with this layout. It recognizes older installations through `modloader/.data/layout.gz` and creates a new folder using `engine/layout.gz`. Older updaters expect the old directory structure. Always extract a manual update into a fresh folder.

The ZIP carries common import blocks once in `engine/import.bin`. On first use, the engine combines those blocks with verified original data according to `engine/recipes.gz`. It checks each result before placing it in its mod folder. Missing generated files can be rebuilt. A changed bundled file fails verification, so put custom replacements in a separate higher-priority mod. Individual sound effects ship as WAVs. The engine assembles sound banks and decodes radio tracks in the runtime cache. The loader still uses its native plugin paths inside that cache.

| Open | Argument | Mode |
| --- | --- | --- |
| `re3.exe` | None | Base game |
| `re3.exe` | `--preset "City Lights"` | Base game with a [custom preset](../README.md#mod-presets) |
| Demo | `--demo` | E3 demo |
| GTA III Beta | `--story` | Story |

Following [FulGer's first-launch convention](https://github.com/FulGerNet/III-beta/blob/v0.2.0/README.md), choose the classic GTA III root once. Keep the installation available. The engine saves `DataPath` under `[Game]` in `race-n-chase.ini` beside the executable and asks again for missing or incompatible data. Canceling leaves the saved selection intact. That file is the global control: the banner, Extended features and cutscene blur or stop-motion. Classic reads the original game files in place.

Direct launch and the shortcuts use one game process. It owns the session lock during folder selection and play. It verifies the import, uses the same recipe snapshot to reconstruct missing data and initializes Mod Loader. The renderer reuses the startup window. Adapter enumeration and checks of the script runtime overlap profile preparation. Device creation and window messages stay on the owner thread. Program files still require matching hashes. See the [startup gate](QA.md#startup-gate) for the first interactive menu measurement.

The **modloader** directory contains 53 shared features, the E3 mission and the bundled mods. Both Open Beta modes use the same mod selection and separate saves. Opening **re3.exe** directly uses the embedded Clean re3 entry point. Its mod selection starts empty. Modifications still lists the full catalog, including Open Beta mods and user folders. The classic preset only sets priority and on or off. The classic profile saves changes independently of Open Beta. First launch resolves the two shortcut icons and prepares files under **%LOCALAPPDATA%/Race-n-Chase/Open Beta**. An untouched preset from the tester or the 35-switch standalone is replaced with the source preset. Customized settings are preserved.

### Mod presets

The standalone build stores mod choices beside the player in **race-n-chase.ini**. With the game closed, add `[Preset.City Lights]` on its own line. Launch `re3.exe --preset "City Lights"`. A preset is a complete list, initially empty. Use the in-game menu to populate it or add one line per loose folder or bundled component ID, such as `My Sunset=70`. Use 1 through 100 for priority. Zero disables a mod. The menu may write `off,70` to remember a disabled mod's priority. Missing folders retain their entries. Names are case-insensitive and allow 1 to 48 ASCII letters, digits, internal spaces, hyphens and underscores. Classic, Story and Demo are reserved.

Normal exit updates only the selected list. Launching directly uses `[Mods]` again. There is no saved preset selector. The previous Classic list and priorities migrate when first opened. An explicitly empty `[Mods]` stays empty. The shared Beta settings migrate from the prior Beta.ini or start from the packaged defaults under **engine**. The resulting `[OpenBeta.*]` sections preserve the two mission choices. Use the game menu to edit them. Do not edit the generated cache.

### Saves and mod changes

Your usual list and every custom preset share controls and the eight slots in `userfiles\classic` beside `re3.exe`. Story uses `userfiles\story` and Demo uses `userfiles\demo`. If you change the map or missions, even within the same preset, start a new game and use an empty slot. Choose **No** at the warning to close the launcher. The check cannot detect every incompatibility.

Close the game before moving saves. To back up, copy the mode folder and `race-n-chase.ini` somewhere safe. Slot 1 is `GTA3sf1.b`. Keep `GTA3sf1.b.darkel` with it if present for Darkel progress. To free a slot, move its files out of the folder. To restore it, preserve any newer progress first and copy the matching files back to the same mode folder.

On the next launch of a mode, an interrupted older session returns its saves to the recorded profile. If ownership is unclear or that profile already has saves, look in `%LOCALAPPDATA%\Race-n-Chase\Open Beta\Recovered` for the preserved session.

### Interface checks

**Beta HUD** starts on in Demo and Story and off in Classic. **Basic Money Font** starts off in every mode. Existing selections take precedence. To change the shared HUD setting, open **Options → Mod Loader → Modifications** in Demo or Story and toggle **Beta HUD**. Quit normally and check the other shortcut.

Set \`RNC_VERIFY_PHOTO_RADIO=1\` during the campaign smoke test to move the photo camera with simulated W input and check the nine station textures after leaving the menu. Check \`verify-photo-radio.txt\` alongside each result. A loaded texture does not establish that the station was selected or displayed. Check station changes in a vehicle as well.

### Campaign smoke test for the QA target

Use an isolated, Defender-checked staging folder. Run each profile twice on the same cache to exercise first launch and restart. Verification uses the hidden D3D9 renderer, silent audio and internal controller input. The supplied classic installation is used only for the test session.

```powershell
$env:RNC_VERIFY_SCROLL = '1'
foreach ($mode in '--stock', '--story', '--demo', '--stock', '--story', '--demo') {
    & .\re3.exe $mode --test $game verify | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Campaign verification failed for $mode" }
}
```

Check fresh `verify-result.txt` reports under `.test` for Classic and `.test/.cache/Beta/Story` and `.test/.cache/Beta/Demo` for the two Beta modes. Expect 80 missions for each campaign, one for Demo, matching settings, a captured frame and movement over 0.5 units. Graphics logs should appear in the corresponding `userfiles/classic`, `userfiles/story` and `userfiles/demo` folders beside the player. Check `verify-scroll.txt` for two steps down and one up, `verify-settings.txt` for each overflowing settings page and `verify-pixel.txt` for live switching. With MSAA off, expect PixelGFX off by default on Classic.

### Mod priorities

The integrated menu uses the [Mod Loader](https://github.com/thelink2012/modloader) range of 0 through 100. Left and right change priority. Select resets it to 50. Zero disables the mod. Higher priorities load last and win file conflicts. Equal priorities load in case-insensitive folder order. Priority changes apply during play and are saved on normal exit.

Within one priority level the loader resolves the whole texture dictionary first, then applies the named textures in `texture-overlays` in folder order. This applies to loose TXDs and streamed archive members. At the default 50, GTA3D Car Reflections replaces only `reflection01` in the dictionary supplied by Yellow Street Newspaper. A whole dictionary at a higher priority replaces the lower layer, including its patches.

The 53-switch preset shows 50 on 49 rows. Beta Timecycle, Cartel Summer D, Canopy Shadows and Petrol Advertising use 100 to override competing files. A group with mixed priorities displays 50 and keeps its internal file order until the player changes that row. Changing a group sets every member to the chosen value and can change which assets win within the group.

Changes to streamed files, placements and collision data can take time to rebuild. A failed switch should leave the old choice active. Changing the running mission program requires a new game.

Run [verify_switches](../mods/open_beta/verify_switches.py) on a disposable copy with an isolated launcher callback. Keep the same test cache. The callback takes the mode and a live-test flag, sets **BETA_LIVE_CHECK=1** for live runs, waits for successful exit and returns the observed game PID. Check the exact restored component set, each catalog row and its ownership in both modes. Check visuals separately.

### Standalone plugins

[Native modules](../mods/open_beta/native) build as x64 ASIs in the associated mod folders. The player checks their hashes and loads registered providers. The manifest also carries internal registration data for the loader. Do not copy private cache files into a mod folder. The package checks reject loose XML files and groups that contain only documentation or settings.

The private build uses the [CLEO Redux 1.6.0 portable x64 release](https://github.com/cleolibrary/CLEO-Redux/releases/tag/1.6.0). Keep the matching private **re3.pdb** with the player. The gameplay process initializes Redux from the player directory so **cleo** is shared across profiles. Use trusted JavaScript or TypeScript scripts there. Compiled CLEO **.cs** scripts are unsupported on this target. See the [upstream instructions](https://re.cleo.li/docs/en/installation.html).

For an installed update with a saved DataPath, run **re3.exe <profile flag> --prepare-only** once per profile while the game is closed. Use **--stock** for direct launch. This validates the installation and prepares that profile’s data in the normal cache without opening a game window. It fails if no original game is configured. Keep this separate from verification on disposable copies.

Measure setup with **--story --test <game> prepare** on an empty test cache. Use a separate extraction for the [mandatory startup gate](QA.md#startup-gate). The verifier discovers every shortcut from the package definition and also checks direct launch. Keep both timing reports with the player hashes. Each measured menu response must beat the reference median and take less than one second.

## Legacy three-shortcut package

The private candidate keeps the original executable and its two profile sections. It disables Beta Menu Colours by removing just that entry from the enabled list. The overlay remains available. The three shortcuts use the bundled Claude icon independently of the executable’s embedded artwork. A replacement player needs security clearance, complete runtime checks and a new release lock before packaging.

A compiled engine alone does not supply game data, runtime resources, the trainer or all Open Beta art and audio. The private candidate uses the exact previously tested player. With the verified original two-shortcut package, run

```powershell
python -B -m tools.open_beta.package original-pair.zip Race-n-Chase-Open-Beta-1.0-win64.zip
python -B -m tools.open_beta.verify --candidate Race-n-Chase-Open-Beta-1.0-win64.zip
```

The packager verifies the input, scans the staged executable with Microsoft Defender, builds three relative links, replaces the player notes, checks the output and writes a SHA-256 sidecar. The verifier checks the candidate preset hash, bundled icon, setup script, shortcut fields and remaining payload against the reviewed inputs.

After extraction, run **Set up shortcuts.cmd** once. Windows Explorer needs an absolute path for the icon. The script updates only the target and icon of the three shortcuts in the extracted folder. Run it again after moving the folder. The ZIP itself contains relative paths for the icon and runtime.

The base shortcut uses the embedded Story entry point with **--stock**, selects no mods and writes saves under **profiles/Clean re3/classic/userfiles**. Modifications still lists every installed mod. The clean profile runs the engine in a separate session. Do not select the desktop Collection’s Clean re3 profile directly in this standalone package.

Maintainers with private inputs can instead run [build.ps1](../tools/open_beta/build.ps1) with the locked Collection worktree, Workshop revision, reviewed installation, approved player, x64 VC runtime and notices. This route first validates the two-profile source inventory. The [private build guide](https://github.com/darkcenturies/race-n-chase-collection/blob/979c4bb5a9087632580b8af40d0e903d92be00c3/docs/OPEN-BETA.md) documents the verification environment. A new compilation needs its own review before replacing the pinned executable.

```powershell
./tools/open_beta/build.ps1 -Source $source -Collection $install -Player $player -OutputZip $zip -Runtime $crt -Notices $notices -CheckOnly
```

Omit **-CheckOnly** to package. For the original locked pair, run **python -B -m tools.open_beta.verify original-pair.zip**. Use **--session** only with an isolated extraction exercised by the full live verifier and the reviewed base data. See [QA](QA.md) and [release requirements](../PUBLISHING.md).
