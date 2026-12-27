# Race'n'Chase with Open Beta 1.0

## Startup gate

Use the private x64 QA target on Windows with Python 3.11+, pywin32 and psutil. Run from the matching source tree on a disposable extraction with a separate original PC game directory. Keep the same cache and mod selections across rounds.

```powershell
python -B -m mods.open_beta.verify_startup --root $folder --game $game --runs 3 --diagnostic --report $report
if ($LASTEXITCODE -ne 0) { throw "Startup gate failed" }
```

For optional performance comparisons use the [reference procedure](REFERENCE.md). Match the renderer, output size, audio, movie settings and direct executable entry point. Add `--dxvk` for the pinned translator on an unswitched desktop where native D3D9 cannot open an adapter. Keep verification data separate from the active installation. The automatic test supplies the game path and skips Explorer icon refresh.

Time from immediately before process creation through presentation of the first frame showing a selection changed by a Down input. Both endpoints use the same Windows performance counter. Verification injects the edge in normal controller dispatch and restores the controller state. Check matching process ID and frequency, changed selection on the same page, fresh output and a timestamp inside the observed process lifetime. The window and later screenshot times are diagnostics. Require a fresh gameplay report with matching renderer settings and campaign, movement and a complete capture.

Test direct launch and every packaged shortcut. Keep one initial setup pass per profile and at least three measured rounds in rotation. All runs must reach the interactive menu and verified gameplay. Archive every sample. The optional FulGer and one-second comparisons are diagnostic only.

The private build uses a fresh extraction. After startup testing it runs `python -B -m mods.open_beta.verify_slots --root $folder --game $game --report $slots` with the reviewed DXVK translator in the test copy. Use empty Story slots only. The hidden controller skips objectives by running the first three Luigi success routines in the PC script. It checks refusal during the opening streamed mission, saves outside the mission, exits, then loads each slot in another process through the load screen. It compares money, last mission, completed count and slot hashes. This covers early Story persistence. Manual interaction, full campaign progression, other profiles and legacy saves need separate coverage.

On install or first import the launcher verifies the original files and generated data. During repeat launches it checks file identity, size, timestamps and recipe identity. Replacing a file or changing its contents must force validation, even when its size and written time are restored. An unchanged hard link made by the game must not force another content read. Test these cases with `python -B -m unittest discover -s tests -p test_asset_receipts.py`. Executable providers still undergo independent integrity checks.

## Live providers and CLEO Redux, 26 December 2026

The Windows x64 Release player built from `312b178` plus the live changes had SHA-256 `02839b5ad6252e1239bd3a78d0619e4be8d2c24afaf81c543a94b0fc54397a70`. Tests used an unswitched desktop, hidden D3D9 through DXVK and silent OpenAL. The private test copy used the December 26 profile assets with updated registrations, plugins and player.

- Classic toggled eight rows including Gold Bullion, Scene Skip, Police Door Cover and Street Musicians. Priority went from 50 to 51 and back. A separate empty named preset and return to Classic also reached gameplay.
- Story and Demo each toggled and restored all 54 rows in one process per profile. Both restored 132 selected components. The Story city check reported 1,011 stream changes, 1,029 placements and 373 collision changes. Large resource updates can take seconds. An incompatible mission program still requires New Game.
- The same disposable JavaScript file logged a marker from the player directory. Redux 1.6.0 identified the game as re3 version 2.0.0.0. Its 39 unknown version messages disappeared after dropping the unsupported 1.1 tag from 13 dual-tagged definitions. All 1,417 commands were retained. This check covers JavaScript startup, without testing TypeScript or each command. Redux reported no compiled CLEO script support on this host.
- The x64 Vehicle Dynamics plugin read Handling values 1, 0 and 1 across file replacements in one process. This separate settings probe did not measure vehicle motion.

## Scene transitions and skip input, 26 December 2026

The Windows x64 desktop integration used framework `4f3d563` plus this change and the Harbor overlay from Collection `21fbb0a5`. The tested player SHA-256 was `b23ac43df6f1fbf75b297e4bc799bc113df5ffbd177024e386742da6a7d620ff`. Runs used temporary files, unswitched desktops, silent OpenAL and 1280 × 720 Direct3D 9 through DXVK. Native Direct3D 9 could not open an adapter on that desktop. The test translator stayed outside the installation.

### Give Me Liberty

Use the [isolated verification procedure](BUILDING.md#campaign-smoke-test) in Story. Keep each run's fresh reports together. Scene Skip has two distinct paths. The ordinary menu test exercises the switch. Repeat these gameplay checks using the same build and game settings.

1. **Early press** — Set `RNC_VERIFY_EARLY_CROSS=1`, `STORY_SKIP_CHECK=1` and `STORY_SKIP_EARLY=1`. The hidden controller taps Cross once during flyby setup and Space once at the first script lock. The old code missed both. The fixed player finished the native scene on tick 4 and returned control in 245 ms after Space.
2. **Disabled** — Repeat with Scene Skip off. Native skip still works. The scripted scene played through in 9,787 ms, without acceleration.
3. **Late press** — Enable Scene Skip and keep only `STORY_SKIP_CHECK=1` from the three flags. The delayed Cross press returned control in 144 ms. These timings describe one PC. The input harness does not test physical devices.
4. **Transition** — Clear all three flags. Set `BETA_BORDER_CHECK=1` and `RNC_VERIFY_SCENES=1`. The first allows a longer view before the ordinary intro skip. The second records up to 300 pre-present samples as a concatenated PPM stream and a CSV of times, camera positions and game state. Allow 1 GB per run at 720p. Run `python -B mods/open_beta/verify_scenes.py early disabled late transition` with the four report directories in that order. Inspect the returned frame pair and the following camera movement.

At the same camera position on frames 156 and 157, the centre 640 × 230 pixels changed by a mean absolute 24.49 levels per RGB channel before the fix and 2.97 after it. The same measurement was 3.15 with cutscene blur off and 2.92 with stop motion on. Measurements used decoded 10 fps verification clips and an 8-bit scale. Moving props and compression affect the result. Inspect the actual camera pan for trails as well. The comparison build used the earlier engine with the same recording and input probes. Other fire changes landed between builds.

### Mod checks

Both Story and Demo passed all 54 switch checks. In each mode 38 ran in the same process, including 19 state or request checks. The other 16 were switched off as a group and restored in fresh processes. Active components went from 132 to 40 and back to 132. This covers the tested configuration. It does not certify every mission, sound, save, mod combination or replacement asset. No campaign was completed.

## Standalone presets, 26 December 2026

**Private candidate only.** The player and payload were built from clean main at e21d7b0 with the [preset implementation](https://github.com/darkcenturies/race-n-chase/commit/ba553a692f0c22da70ab1b55067a195a83efb95c). The follow-up README correction at 7ae6572 left the engine and packaging inputs unchanged. The earlier three-shortcut builds below describe older packages. [Build and launch guide](BUILDING.md#mod-presets) and [publication checks](../PUBLISHING.md).

| Windows x64 Release | SHA-256 |
| --- | --- |
| re3.exe | 1b7b7643ed2825922306aaf13cd1a0f119569e743bc87c09c55b338d92e6b889 |
| ZIP | 35dbc7065d439249f7af029c4bb2e6b83b74f11f4e777a4f8e91518c4b630d92 |
| File manifest | c39552d21437a889726ecee1df0b77c5dc532e0dd83ae095260c765132485a26 |

All 50 source tests passed with the full asset fixture and corrected README. The launcher test imported a prior Classic selection at priority 61. The menu commit test disabled the same mod at 83 in a named preset. Starting new processes restored the preset choice and then the original Classic selection. The warning test used a dummy map, a mission script, a timecycle replacement and an inert save slot. A separate Windows dialog test selected No. No player saves were used.

The ZIP passed all 1,962 CRCs and file hashes. Windows resolved both Beta shortcuts to the extracted player. Classic has no shortcut. The player, staging tree and extracted test copy passed Defender checks with real-time protection on. Gameplay used Windows x64 Direct3D 9 through DXVK 3.1.1 Vulkan at 1280 by 720 on unswitched desktops with silent audio. The test translator stayed outside the ZIP.

Ten processes reached gameplay with fresh renderer reports and captured frames. The first direct Classic launch had zero active mods. Both Beta modes passed 37 in-session checks and 16 pending changes each. After restart with the group disabled, both retained exactly 40 components. Restoring the original selection returned both to 132. A disposable loose timecycle folder then appeared at priority 72 as the sole active component of the City Lights preset. An empty preset and another direct launch both showed zero active mods. The usual selection stayed empty. Only race-n-chase.ini changed among the packaged files. The ZIP hash still matched.

These checks used the isolated verification path with a preselected source directory. The menu commit test used the real managed code with a synthetic menu change file. The save warning used a fixture, separate from the gameplay runs. The prior diagnostic save round trips, native D3D9, audible playback, manual save compatibility and a complete campaign have not been verified on this exact binary. The historical security hold and third-party distribution review remain open.

## Standalone private candidate from cff93c1, 26 December 2026

**Private testing only.** This new three-shortcut package differs from the earlier desktop playtest and the [held December player](#standalone-build-on-hold). The [publication checklist](../PUBLISHING.md), including security review, the asset permissions in [credits](../CREDITS.md) and review of this new player and lock, remains open. See [engine sources and build steps](BUILDING.md).

| Windows x64 Release | SHA-256 |
| --- | --- |
| re3.exe | 18867b8be03b994f256f08c9eb96b34e70b37198c9703aae5873ac4ffe8dba90 |
| ZIP | 8229a54a777953bbf9a81a86d8edd44e400012e992ad0d5b788548644852ab86 |
| Per-file manifest | ad15776c56c1383701a98baacf1cebf38ebd73545a4c2ab8a95f0489758237fc |

The clean source build compiled the player, Mod Loader and eight plugins. Mission generation matched all four locked outputs. The package contained 1,963 files. All CRCs, extracted hashes and three Windows shortcut targets and arguments passed. Defender scans passed with real-time protection on. Scans cannot clear the historical quarantine.

### Launch measurements

The test used the same PC and classic installation with the game folder already selected. Time starts before parent process creation. Setup uses a separate fresh extraction in prepare-only mode. Window times use hidden game windows on unswitched desktops. The menu measurement ends at the first new frame-30 capture. Each timed launch continued into gameplay. The Windows file cache was uncontrolled and other jobs were running. The tests omit folder browsing and shortcut icon refresh.

| Story, seconds | Desktop playtest | Extracted candidate | [FulGer v0.2.0](https://github.com/FulGerNet/III-beta/tree/v0.2.0) |
| --- | ---: | ---: | ---: |
| Fresh setup only | unmeasured | 7.293 | 29.920 |
| Empty cache to window | 9.695 | 10.873 | unmeasured |
| Next three windows | 4.394 / 5.140 / 3.037 | 5.366 / 1.520 / 1.780 | 0.868 / 0.634 / 0.571 |
| Median repeat to window | 4.394 | 1.780 | 0.634 |
| Median repeat to menu capture | 5.469 | 2.937 | unmeasured |

The comparison uses the 22 December same-PC record for FulGer. Its 640 by 480 window estimate adds a separately timed [readiness check](https://github.com/FulGerNet/III-beta/blob/v0.2.0/utils/windows-release/Setup.ps1) to direct launches. The executable alone had a 0.323 s median. The current runs used Direct3D 9 through DXVK 3.1.1 Vulkan at 1280 by 720 with silent audio. The translator was added to the test copies only. The desktop and candidate packages differ. These samples do not isolate the effect of one code change.

The candidate reused verified directory metadata during staging and validated the original import against one recipe snapshot in the child. Each executable still requires its expected hash. The first repeat checks the newly generated files. The next three prepare-only times were 2.547, 1.385 and 1.282 seconds. Demo took 3.203 and 3.039 seconds to the window after Story. Classic took 1.951 and 2.499. Story and Classic reported 80 missions each and Demo reported one. The Classic active selection was empty.

### Save and settings checks

New slots still use direct creation. Overwrites now write beside the slot and replace it only after successful serialization and close. A native harness injected short writes at 45 positions and the previous bytes survived each one. The separate [regression test](../tests/test_save_overwrite.py) covers partial writes, forced process termination, close errors, locked and read-only files. Abrupt termination can leave an ignored temporary file. Power loss and consistency of the separate Darkel progress file remain unverified.

The diagnostic x64 player (SHA-256 42072e73e295a8f9718d36c8d62178745631058d0ad002a7fa376146d7940326) added only a test controller to generated verification code after packaging. The controller attempted a save during the opening job, verified refusal, advanced to mission completion logic and saved slot 1. A second process used the loading screen, checked the cash marker and overwrote the slot. A third process loaded the replacement. All six loads identified a 16-byte-truncated slot 2 as corrupt. Only the intended profile and slot changed. Classic loaded 54,601 then 54,602, Story 13,501 then 13,502 and Demo 22,301 then 22,302. The final files passed checksum, aligned payload and five fixed record checks. The controller and test saves are excluded from the ZIP.

Both the locked 35-row fixture and the expanded 53-row fixture passed all 50 source tests. The extracted player completed 20 gameplay runs with distinct renderer PIDs, captured frames, matching settings and movement above 0.5 units. Eight timed runs, six switch runs and six menu runs passed. Each Beta mode exercised 37 in-session checks and 16 pending changes. Disabling the pending group removed exactly 92 active components, leaving 40. Both modes recovered the original 132 after restoration. Two menu runs per profile passed list scrolling, overflow page scrolling and PixelGFX switching. After gameplay all 1,963 packaged files still matched the manifest.

### Before distribution

Exercise the exact ZIP with a regular installation, native Direct3D 9, audible playback, manual save and reload, a campaign playthrough and individual visual checks after restarting. The diagnostic controller skipped normal mission progression. The separate save report from a tester remains unattributed. The first repeat and empty-cache window were slower than the desktop samples. Rerun timings on an idle system before setting launch targets. Repeat the checks for any subsequent engine, asset or packaging changes.

## Standalone release audit, 26 December 2026

**Hold public distribution.** The private desktop playtest and the three-shortcut source package have different contents. None of the four local standalone ZIP manifests checked identified the desktop player. The [release checklist](../PUBLISHING.md), including the asset review in [credits](../CREDITS.md), remains open.

The source suite passed 47/47 at `d3b22a7` with both the 35-row and 53-row fixtures, and 47/47 at `fb9e395` with 53 rows. Keep the empty directories from the locked archive. Omitting them caused the Beta Fireman discovery check to fail. The complete fixture used all 148 hash-checked additions. The later revision changed graphics sources. The runtime evidence below applies to the specific players listed here.

### Desktop playtest

The Windows x64 Release player had SHA-256 `139a93c134d8465c4e75119e3ab035f2d382095c1cb4e85283e97c49d8aead9b`. All 1,853 mapped hashes, the decoder, player identity and four shortcut targets and arguments matched. Isolated copies used a fresh test cache, separate userfiles, silent audio and hidden windows on unswitched desktops. Direct3D 9 through DXVK 3.1.1 Vulkan at 1280 by 720 reached gameplay in Classic, Story, Demo and Forever. Classic reported an empty active list. Match each report to the renderer PID. The reload flag records Manual Reload, not loading a save. Staging scans found no threats. The older quarantine remains a separate review.

Both Beta runs with `BETA_LIVE_CHECK=1` ended in **FAIL**. Each catalog contained 53 rows. The live verifier exercised 37 through immediate checks and logged 16 distinct rows as saved, pending and restored. It treats this restart path as a failure while the integrated composer is active. Count by catalog ID because some rows repeat. The 16 were Beta Cast, City & Roads, Beta Vehicles, Pedestrians, Radar, Story Mission Revisions, Vehicle Finish, Big Ass Bagels, Canopy Shadows, Donkey Does Dallas, Gold Bullion, Liberty City Plates, E3 Space Paint, Yakuza Stinger Trim, Cartel Summer D and Petrol Advertising.

A separate managed selection disabled the 16 together. Demo and Story both entered gameplay with those rows off, then again with the original preset restored. Each reported 40 active components with the group off and 132 after restoration. Individual effects across restarts remain unverified.

### Disposable save slots

A diagnostic build from `d3b22a7` added a controller to the generated verification code. Its SHA-256 was `692fabbc3681d6d7f4db2df23d2fe12562b5ed742f20432b7217e0e3bc4678b3`. The PC slot source matched the [direct-write revision](https://github.com/darkcenturies/race-n-chase-collection/pull/683). The controller checked refusal during streamed mission execution, advanced the opening job to its completion logic, set a cash marker and called the native save routine. Two new processes loaded through the native loading screen. The first changed the marker and overwrote slot 1. The second verified the new value. The menu rejected a 16-byte-truncated control in slot 2 throughout both loads. Other profiles' slot hashes stayed unchanged.

| Profile | First load | Second load | Final bytes |
| --- | ---: | ---: | ---: |
| Classic | 54,601 | 54,602 | 201,820 |
| Story | 13,501 | 13,502 | 201,820 |
| Demo | 22,301 | 22,302 | 201,824 |

All three checksums, aligned payload totals and five fixed record sizes per file passed. The one-job script required an extra padding record. The original reporter's slot, manual save UI, uninterrupted campaign progression, native D3D9, Forever saves and the final extracted player still need independent evidence.

**Failed overwrites can destroy an existing slot.** An adapted Windows harness from the same direct-write revision exercised the generated PC file routines with synthetic state, including eight slots, replay, legacy padding, malformed files, locked slots, close failure and 45 short writes. Every short write reported failure. When the first write returned three bytes, a valid 201,820-byte destination was already truncated to three bytes. Check preservation separately from error reporting. This does not identify the cause of the original tester's report.

## Standalone build on hold

On December 23, Windows Defender quarantined the December 23 tester engine during first launch from the standalone package. Windows reported Trojan:Win32/Bearfoos.A!ml on **modloader/.data/engine/gta3.exe**. The earlier packaging scan and gameplay checks predate this event. The classification is unresolved. Leave the file quarantined and do not install or distribute this candidate.

| Item | SHA-256 from the build manifest |
| --- | --- |
| Engine | `7c11b4f279aeba6b7aa6d2ade5625a04d90ac3bb6322f37087cf8008892d65ca` |
| ZIP | `35bacf41f97613960754175e5e2a2c2855bbb7e019a754735a4cf4a84964f21c` |

Resolve the detection through security review before considering a release. Record the verdict, check the exact binary and repeat installation from a fresh extraction with real-time protection enabled. A clean on-demand scan alone cannot clear this hold.

The session lock prevents concurrent setup and releases when the owning process exits. An existing lock file alone does not mean the session is busy. Do not delete the lock or the profile directory.

## Shared mod selection in source

- The isolated profile tests use the original package assets and the new preset. Both shortcuts resolved identical mod IDs and menu rows. Each of the 35 switches was changed, read back through the other shortcut and restored in both directions. Manual Reload also retained an older Story selection. The short mission used its own 1,332-byte script. The managed tests do not establish gameplay.
- A preliminary Windows run produced all 35 matching menu entries and defaults. Across nine language files, the only addition to the campaign text was the mission completion key E3PASS. The partial live log recorded 31 successful switch changes and restorations, including Manual Reload.
- Microsoft Defender initially passed the staged executable, then detected Trojan:Win32/Bearfoos.A!ml and removed the executable. Windows blocked the next launch with error 225. The cause is unresolved. The final profile changes have only been tested independently of the player. There is no approved replacement binary or ZIP. The base shortcut, full paired gameplay, mission completion and save isolation need verification on a cleared build.

## Earlier three-shortcut Windows candidate

The private candidate retains the reviewed 1.0 engine. Its 1,822 files differ from the original pair by the additional clean shortcut, regenerated Beta links and updated player notes. The original manifest and lock below identify the input. The output SHA-256 is `fb79e3898ec6b06ea31a0cc482b62eb02a45b9930abc3eb97e5c6d5e85348fdb`. CRCs, file checks, Microsoft Defender and Windows resolution of all three targets passed.

- The clean shortcut resolved to the shared player with the stock flag. The child game opened a Direct3D window, reported an empty active list and exited normally. Its main script, handling, timecycle and GTA III directory index matched the installed game. The clean profile had a separate save directory and the Beta preset hash stayed unchanged. This check covered startup, not a save/load round trip.
- The packaged player repeated all 31 Demo and 35 Story switch checks with restoration, 1,111 and 1,133 mounted paths, captures and 5.39 m and 5.41 m movement respectively. Tests used silent audio.
- On a separate source build, the engine, menu, Mod Loader and plugins compiled on Windows x64. The rebuilt engine passed Defender and both gameplay smoke checks with the packaged assets and runtime dependencies. Captures recorded 5.59 m movement in Demo and 5.50 m in Story. The new executable is not in this candidate. The full switch suite above used the original player.
- Nine live-profile regression tests passed with the supplied models. The E3 mission, Marty payphone edits, Paramedic edits and dispatch text regenerated byte for byte from the pinned template and local original script.

## Original two-shortcut package

The Windows x64 ZIP passed CRC, both relative shortcut checks and a readback of 1,821 files. The staged player passed the Microsoft Defender check. The isolated test used original classic PC data, a separate cache, Direct3D 9 and the null OpenAL driver. The release manifest excludes the game installation, local history and saves.

| Check on the packaged player | Demo | Story |
| --- | ---: | ---: |
| Rows toggled both ways and restored | 31 | 35 |
| Apply during the current game | 30 | 35 |
| Need confirmation of New Game | 1 | 0 |
| Need a process restart | 0 | 0 |
| Movement after exercising the menu | 5.39 m | 5.41 m |
| Mounted paths checked | 1,111 | 1,133 |
| Colour filter changed pixels on stable areas | 412,106 | 142,588 |
| Ambient occlusion changed pixels on stable areas | 94 | 863 |

## Launch measurements

The median time to the first 640 Г— 480 game window fell from 1.266 s to 0.841 s in Demo and from 1.273 s to 0.837 s in Story. The reference package measured 0.634 s with its separate preparation check included. Windows timings used three earlier launches and ten new launches per profile on the same PC. The two new batches differed by about 0.24 s. These measurements exclude first setup, loading a save and the time until gameplay.

The player checked the original game on every launch. All 20 timed launches reused the existing files, including 16 after intentionally interrupted starts. In a separate preparation test, toggling ambient occlusion preserved the inventory in both directions. Switching vehicle handling changed the handling data and retained the identities of 1,044 streamed files per profile. All streamed bytes matched before and after the change. Preparation took 1.24 to 1.41 s with a handling change. One preliminary unchanged preparation took 4.20 s without rebuilding. Its cause is unknown.

## Startup settings

Demo and Story both started with E3 Light Glows and Manual Reload enabled. The installed player and the clean extraction switched each off and back on in gameplay. Manual Reload changed the live feature flag. The test did not simulate pressing R. No Light Streaks remained off. Windows resolved both extracted shortcuts to the packaged player with the intended profile arguments. Only the preset and regenerated Windows shortcuts changed in this ZIP.

## City and graphics

The installed player and the clean extraction each passed all 66 edition checks. The ZIP includes the Blinking Blips registration. Its live switch started enabled and restored correctly. The verifier checks the E3 weather table under data/timecyc.dat and confirms the temporary live copy was removed at shutdown. City & Roads groups 39 components. Each edition registered 887 changed stream entries, 1,029 placement changes and 373 collision updates on the first toggle. The verifier checked the casino collision, garden draw distance, fixture counts, active components, timecycle and restoration. It did not drive a full island circuit.

Both editions loaded the E3 Weather table at priority 100 over the Portland table at 99. The persistent table matched the packaged E3 file after the switch checks. The Demo night frames show larger blue streetlight and yellow billboard halos with E3 Light Glows enabled. No Light Streaks starts off. PixelGFX, Twin Towers, vegetation removal and the unrelated character packs are absent from this package.

## Regression tests

This revision passed 111 regression tests and 83 Workshop production checks. The integrated player completed three Demo to regular campaign to Demo round trips in isolation, then another from the clean ZIP extraction. Each ran in a single process. Resetting garage references prevented a crash on return to the smaller Demo world. Removing temporary audio links at the next launch allowed the decoder to finish closing on exit.

A Demo test on the earlier shared player stalled during a campus roof refresh. The game was waiting for a completion signal while the streaming worker had returned to its queue. The revised player uses a bounded wait, checks the amount still queued and waits for the worker to release the channel. The native Windows probe reproduced all 30 original failure cases. All 70 cases passed with the revised method, including missing and stale signals, delayed completion and a read error. That earlier build passed 83 production and 22 focused tests.

The first launch of the preceding candidate failed to create the Direct3D 9 device. Its unchanged retry succeeded. The cause was undetermined.

## What was observed

The hidden verifier calls the same menu handler as the player, reads the saved selections and checks live consumers. The tests restored the original choices and left user settings and saves unchanged. Both runs loaded system Direct3D 9 without a child game process. The test required a frame capture, movement and the automatic refresh setting. The script transition test from the extracted player went from 1 E3 mission to 80 regular missions and back in one process. It also switched radio, sound effects and animations both ways during the regular game.

The filter and ambient occlusion tests checked shader execution after both changes. For the image check we selected pixels with a mean absolute RGB difference of at most two between the initial and restored frames, then counted pixels that differed by at least four levels from their midpoint on the changed frame. This reduces motion noise. These counts measure visible changes. Historical fidelity needs separate review.

All eight supplied Claude files matched the release manifest byte for byte. All 20 Story outfit assets matched the preceding package, including the Beta 1 model and texture relocated from the shared GTA 2000 cast folder. The player check identified the supplied model by 1,279 vertices, 220 head vertices and 19 materials, and Alex by 1,936 vertices, 298 head vertices and 16 materials. It checked the default, both previews, the prison and opening variants, and restoration of the saved selection. Vehicle checks cover the seven two-level wheel templates and their selected rim and tyre materials.

The Collection verified 459 private inputs, six Portland parts and 81 building decisions. The full Trenton block was checked in 15 Workshop views per edition. Two previously removed bridge overrides remain absent. The map ledger documents the E3 and July differences and inferred tower slope.

The Alpha Humvee was introduced deliberately by [Collection #586](https://github.com/darkcenturies/race-n-chase-collection/pull/586) in slot 96. The older recording predates the override. The February view supports the square body, with the exact model and olive finish inferred. The earlier comparison also found Transit, school bus, Fire Truck and Securicar changes. These choices were preserved.

## Limits

The switch checks exercise each bundled row individually. They do not prove every combination, future third-party mod, physical controller sequence or a full campaign. The tests used MSAA off, supported depth textures and silent OpenAL. They checked sound bank data and decoder activity without judging speaker output. An already running mission can finish with its loaded block. Reference-counted models can stay in use and traffic paths are built at world load. The historical photo review remains separate from technical release verification.
