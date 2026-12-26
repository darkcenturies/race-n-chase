# Race'n'Chase with Open Beta 1.0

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
