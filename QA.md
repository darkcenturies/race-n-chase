# Open Beta 1.0 RC1 verification

**The universal live-switch requirement remains open.** Automatic refresh is enabled in the packaged configuration and both mounted copies. We exercised the native menu command for every row and checked the temporary selection record in both directions. The engine acknowledged and restored 14 Demo and 16 Story switches in process. All other changes kept their pending marker. No relaunch was used to count a switch as live.

| Test from the candidate ZIP | Demo | Story |
| --- | ---: | ---: |
| Live menu entries | 14 | 16 |
| Entries pending restart | 27 | 28 |
| Menu rows exercised | 41 | 44 |
| Player movement after first set of switches | 5.59 m | 5.50 m |
| Movement on a second launch | 5.59 m | 5.51 m |
| Selected mount paths verified | 1,099 | 1,101 |
| Expected R31 files present | 420 | 420 |
| Removed bridge overrides absent | 2 | 2 |

The isolated x64 player passed the Collection's Defender checks. The ZIP is 688,592,614 bytes. Its CRCs, SHA-256, 1,919 file hashes, 235 explicit directories and both relative shortcut targets passed validation. There are 139 underlying component IDs. The two profiles group them into the [menu entries](switches.csv). Eight image recipes preserve directory order and 331 byte-range references resolve against the existing original installation.

Both runs used the integrated host and the operating system's Direct3D 9 library. After preparing the selected profile, the same process entered gameplay, changed and restored the switches, advanced the player and captured the render target. The test did not control the desktop. Story rendered the main menu, changed four background sprites, refreshed the same numbered loading screen, accelerated the opening and returned control. Demo went directly to the Red Light District. Both kept the selected profile state. The visible HUD, pager, map and opening locations were inspected in the final captures.

The first candidate exposed two file-based toggles that failed on a reused Story mount. The revised player uses staged selectors and validates the loaded menu sprites and three handling flags. The review also caught the selected Steam folder's replacement font. For the matching HD input the player resolves a hash-checked clean import from the Collection, preserving the intended pager font and the two symbol masks. A different original game or a machine without that clean import can produce a different HUD.

A separate comparison of mounted gameplay files found zero differing files among the 1,575 in the Demo package and 1,594 in Story. This excludes optional inactive components from other editions, configuration, libraries and logs.

The current data and profile suite passed 85 tests. The installed map suite passed 41, and the production integration command passed its own 83 checks. These suites overlap. The original cinema and optional Twin Towers generators required historical donor files from before the Portland consolidation. Their 17 separate checks used pinned originals, including a reconstructed dictionary with the exact source digest.

The Alpha Humvee was introduced deliberately by [Collection #586](https://github.com/darkcenturies/race-n-chase-collection/pull/586) in slot 96. The older recording predates the override. The February view supports the square body, with the exact model and olive finish inferred. The earlier comparison also found Transit, school bus, Fire Truck and Securicar changes. These choices were preserved.

## Limits

The menu test drives the game's toggle function and checks the selection receipt. It discards the test changes before they can touch user settings. It is not a manual navigation or long-save test. A live result means the relevant settings, asset readers, services or loaded resources switched and restored. It does not certify every visual effect, audible playback, existing vehicle instance or future third-party mod. The tests used null audio, no MSAA and supported depth. They did not cover a full campaign, live traffic through every junction, or a full pass over historical screenshots. The separate west sidewalk loop, E3 versus July differences and inferred tower slope are documented in the Collection.
