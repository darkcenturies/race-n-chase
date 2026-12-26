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

- **prepare.py** generates the editable engine and loader under **build/source** and compiles **build/engine/src/Release/re3.exe** and the loader under **build/modloader/bin/Release**. The menu tables are linked into the executable. Omit **--compile** for source preparation only. To select a toolchain, add **--generator "Visual Studio 18 2026"**. Preparation requires a fresh output directory to avoid overwriting your edits. Use **--work build2** to start a new one.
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

The December 23 tester [remains on hold](QA.md#standalone-build-on-hold). Its ZIP and player are excluded from this workflow. Build a private candidate on clean, fetched main with the locked 1.0 asset archive, a clean classic PC installation and [the pinned dr_flac header](https://github.com/mackron/dr_libs/blob/dfbebc36e7a17a0f9511798c1bd77d96f0e74413/dr_flac.h). Install FFmpeg on PATH and use fresh output paths outside the game.

```powershell
New-Item -ItemType Directory -Path "$work/cache" -Force
Copy-Item -LiteralPath $title -Destination "$work/cache/title.ppm"
python -B -m standalone.source --work $work
python -B missions.py --work $work --game $game
python -B -m standalone.build $assets $game $header $folder $zip --source-work $work --collection $collection
```

If the local Collection predates the airflow update, append `--pixel-module $pixel` to the build command. Set `$pixel` to the reviewed Forever `modloader/.data/forever/shared/PixelGFX/native/PixelGFX.val`. Both input paths require the same pinned SHA-256.

Use the private Collection installation for **$collection** and the [pinned title artwork](https://github.com/darkcenturies/race-n-chase-collection/blob/3c7a9792f67939570727e1d81ccf19ae400cb992/assets/editions/iii-beta/magazine/title.ppm) for **$title**. The private builder requires the generated magazine title. Ordinary source builds without the artwork omit that replacement. The [supplement](../standalone/additions.json) names the 148 permitted model and texture inputs and pins each hash. [Forever staging](../standalone/forever.py) checks the Collection PixelGFX module, configuration and classic weather and particle tables against pinned hashes. The Harbor Nights presets and window replacement rules come from Collection revision `b349783f`. The Collection executable and profiles are excluded.

[Source preparation](../standalone/source.py) compiles the game, Mod Loader and eight plugins and records their hashes and source revision in **compiled.json**. Keep this local record with the ZIP, SHA-256 sidecar and per-file manifest. The [packager](../standalone/build.py) requires all ten outputs. It uses the repository preset and reads mod assets, the trainer and required runtime libraries from the locked archive. It checks Defender Antivirus and real-time protection before and after each scan, scans the complete staging folder and compares its contents before ZIP creation. A passing build is only a private candidate. Follow the [release checklist](../PUBLISHING.md) and stop on any detection.

### Standalone startup

The root **re3.exe** is the source-built game. **modloader.asi**, **OpenAL32.dll** and **libmpg123-0.dll** sit beside it, matching the Collection layout. First-launch setup and the reconstruction recipes live in the executable and **modloader/.data**. The engine is linked with the static Visual C++ runtime, so the package does not ship the VC runtime DLLs.

| Shortcut | Argument | Profile |
| --- | --- | --- |
| Race'n'Chase | `--stock` or no argument | Classic |
| GTA III Beta Demo | `--demo` | E3 demo |
| GTA III Beta | `--story` | Story |
| GTA III Forever | `--forever` | Harbor Nights |

Following [FulGer's first-launch convention](https://github.com/FulGerNet/III-beta/blob/v0.2.0/README.md), choose the classic GTA III root once. Keep the installation available. The engine saves `DataPath` under `[Game]` in `race-n-chase.ini` beside the executable and asks again for missing or incompatible data. Canceling leaves the saved selection intact. That file is the global control: the banner, Extended features and cutscene blur or stop-motion. Classic reads the original game files in place.

Each shortcut opens the same executable. After folder selection the first instance calls `Process.Start` once for a game instance of the same root executable and waits for its exit code. The game instance stages data, owns the session lock, initializes Mod Loader and runs the native game. Beta contributes the mod selection and missions. Live resource changes stay in the game process.

The **modloader** directory contains 53 shared features, the E3 mission and a private **.data** directory. Both Open Beta modes use the same mod selection and separate saves. The classic shortcut uses the embedded Clean re3 profile. Its mod selection starts empty. Modifications still lists the full catalog, including Open Beta mods and user folders. The classic preset only sets priority and on or off. The classic profile saves changes independently of Open Beta. First launch resolves shortcut icons and initializes settings under **%LOCALAPPDATA%/Race-n-Chase/Open Beta**. An untouched preset from the tester or the 35-switch standalone is replaced with the source preset. Customized settings are preserved.

### Interface checks

Basic Fonts and Beta HUD start off across all four modes. The separate Harbor Night Menus and Harbor Night HUD modules are opt-in for GTA III Forever. Restart after changing either Harbor module. The build generates both .val files alongside re3.exe. The packager records their hashes in the launcher manifest.

Set \`RNC_VERIFY_PHOTO_RADIO=1\` during the campaign smoke test to move the photo camera with simulated W input and check the nine station textures after leaving the menu. Check \`verify-photo-radio.txt\` alongside each result. A loaded texture does not establish that the station was selected or displayed. Check station changes in a vehicle as well.

### Campaign smoke test

Use an isolated, Defender-checked staging folder. Run each profile twice on the same cache to exercise first launch and restart. Verification uses the hidden D3D9 renderer, silent audio and internal controller input. The supplied classic installation is used only for the test session.

```powershell
$env:RNC_VERIFY_SCROLL = '1'
foreach ($mode in '--stock', '--forever', '--story', '--demo', '--stock', '--forever', '--story', '--demo') {
    & .\re3.exe $mode --test $game verify | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Campaign verification failed for $mode" }
}
```

Check fresh `verify-result.txt` reports under `.test` for Classic, `.test/.cache/Forever` for Forever and `.test/.cache/Beta/Story` and `.test/.cache/Beta/Demo` for the two Beta modes. Expect 80 missions for each campaign, one for Demo, matching settings, a captured frame and movement over 0.5 units. Graphics logs should appear in the corresponding `userfiles/classic`, `userfiles/forever`, `userfiles/story` and `userfiles/demo` folders beside the player. Check `verify-scroll.txt` for two steps down and one up, `verify-settings.txt` for each overflowing settings page and `verify-pixel.txt` for live switching. With MSAA off, expect PixelGFX ready on Forever and off by default on Classic.

### Mod priorities

The integrated menu uses the [Mod Loader](https://github.com/thelink2012/modloader) range of 0 through 100. Left and right change priority. Select resets it to 50. Zero disables the mod. Higher priorities load last and win file conflicts. Equal priorities load in case-insensitive folder order. Settings persist when the game closes normally and take effect on restart.

The 53-switch preset shows 50 on 49 rows. Beta Timecycle, Cartel Summer D, Canopy Shadows and Petrol Advertising use 100 to override competing files. A group with mixed priorities displays 50 and keeps its internal file order until the player changes that row. Changing a group sets every member to the chosen value and can change which assets win within the group.

Live changes reuse the running session. File readers resolve their own data from the enabled mods and original files. Beta Cast, City & Roads, Beta Vehicles, Pedestrians, Radar, Story Mission Revisions and Vehicle Finish now wait for a restart. Test those changes across launches. A pending setting alone does not verify its effect in the game.

## Legacy three-shortcut package

The private candidate keeps the original executable and its two profile sections. It disables Beta Menu Colours by removing just that entry from the enabled list. The overlay remains available. The three shortcuts use the bundled Claude icon independently of the executable’s embedded artwork. A replacement player needs security clearance, complete runtime checks and a new release lock before packaging.

A compiled engine alone does not supply game data, runtime resources, the trainer or all Open Beta art and audio. The private candidate uses the exact previously tested player. With the verified original two-shortcut package, run

```powershell
python -B package.py original-pair.zip Race-n-Chase-Open-Beta-1.0-win64.zip
python -B verify.py --candidate Race-n-Chase-Open-Beta-1.0-win64.zip
```

The packager verifies the input, scans the staged executable with Microsoft Defender, builds three relative links, replaces the player notes, checks the output and writes a SHA-256 sidecar. The verifier checks the candidate preset hash, bundled icon, setup script, shortcut fields and remaining payload against the reviewed inputs.

After extraction, run **Set up shortcuts.cmd** once. Windows Explorer needs an absolute path for the icon. The script updates only the target and icon of the three shortcuts in the extracted folder. Run it again after moving the folder. The ZIP itself contains relative paths for the icon and runtime.

The base shortcut uses the embedded Story entry point with **--stock**, selects no mods and writes saves under **profiles/Clean re3/classic/userfiles**. Modifications still lists every installed mod. The clean profile runs the engine in a separate session. Do not select the desktop Collection’s Clean re3 profile directly in this standalone package.

Maintainers with private inputs can instead run [build.ps1](../build.ps1) with the locked Collection worktree, Workshop revision, reviewed installation, approved player, x64 VC runtime and notices. This route first validates the two-profile source inventory. The [private build guide](https://github.com/darkcenturies/race-n-chase-collection/blob/979c4bb5a9087632580b8af40d0e903d92be00c3/docs/OPEN-BETA.md) documents the verification environment. A new compilation needs its own review before replacing the pinned executable.

```powershell
./build.ps1 -Source $source -Collection $install -Player $player -OutputZip $zip -Runtime $crt -Notices $notices -CheckOnly
```

Omit **-CheckOnly** to package. For the original locked pair, run **python -B verify.py original-pair.zip**. Use **--session** only with an isolated extraction exercised by the full live verifier and the reviewed base data. See [QA](QA.md) and [release requirements](../PUBLISHING.md).

## GTA III Forever lighting

The Harbor Night PixelGFX Preset activates the window atlas only in Forever.
The matching shared module uses the glass details in both the scene and water
reflections. Material names select a page of 64 layouts. Measure only glass
in 128-unit UV space and keep the header sorted. Exclude shutters, signs and
baked night cards. Suppress a timed light mesh only after checking its detailed
and distant replacements. The room occupancy threshold decreases from 43%
at 22:00 to 14% at 03:00. The two colored rooms are tied to placements of
model 334 in Hepburn Heights. Check both faces and the repeated upper floors.

Extra Lights is a separate Forever replacement mod. Its table has one model
ID, model name and radius in game units per line. Only visible zero-range
fixtures gain a light. The engine retains the existing color and schedule.
Test with PixelGFX disabled, then reverse the two selections and restart.
Classic, Beta Story and Demo should receive no fixture table.
