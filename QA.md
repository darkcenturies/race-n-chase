# Open Beta 1.0 verification

The Windows x64 ZIP passed CRC, both relative shortcut checks and a readback of 1,929 files. The staged player passed the Microsoft Defender check. The isolated test used original classic PC data, a separate cache, Direct3D 9 and the null OpenAL driver. The release manifest excludes the game installation, local history and saves.

| Check on the packaged player | Demo | Story |
| --- | ---: | ---: |
| Rows toggled both ways and restored | 46 | 50 |
| Apply during the current game | 45 | 50 |
| Need confirmation of New Game | 1 | 0 |
| Need a process restart | 0 | 0 |
| Movement after exercising the menu | 5.39 m | 5.41 m |
| Mounted paths checked | 1,110 | 1,112 |
| Colour filter changed pixels on stable areas | 467,592 | 192,164 |
| Ambient occlusion changed pixels on stable areas | 22 | 6,832 |

## Regression tests

A Demo test on the earlier shared player stalled during a campus roof refresh. The game was waiting for a completion signal while the streaming worker had returned to its queue. The revised player uses a bounded wait, checks the amount still queued and waits for the worker to release the channel. The native Windows probe reproduced all 30 original failure cases. All 70 cases passed with the revised method, including missing and stale signals, delayed completion and a read error. The integrated build passed 83 production and 13 focused tests.

The first launch of the preceding candidate failed to create the Direct3D 9 device. Its unchanged retry succeeded. The cause was undetermined.

## What was observed

The hidden verifier calls the same menu handler as the player, reads the saved selections and checks live consumers. The tests restored the original choices and left user settings and saves unchanged. Both runs loaded system Direct3D 9 without a child game process. The test required a frame capture, movement and the automatic refresh setting. The script transition test separately went from 1 E3 mission to 80 regular missions and back in one process. It also switched radio, sound effects and animations both ways during the regular game.

The filter and ambient occlusion tests checked shader execution after both changes. For the image check we selected pixels with a mean absolute RGB difference of at most two between the initial and restored frames, then counted pixels that differed by at least four levels from their midpoint on the changed frame. This reduces motion noise. These counts measure visible changes. Historical fidelity needs separate review.

All eight supplied Claude files matched the release manifest byte for byte. All 18 Story outfit assets matched the previous candidate. The player check identified the supplied model by 1,279 vertices, 220 head vertices and 19 materials, and Alex by 1,936 vertices, 298 head vertices and 16 materials. It checked the default, both previews, the prison and opening variants, and restoration of the saved selection. Vehicle checks cover the seven two-level wheel templates and their selected rim and tyre materials.

The Collection verified 459 private inputs, six Portland parts and 81 building decisions. The full Trenton block was checked in 15 Workshop views per edition. Two previously removed bridge overrides remain absent. The map ledger documents the E3 and July differences and inferred tower slope.

The Alpha Humvee was introduced deliberately by [Collection #586](https://github.com/darkcenturies/race-n-chase-collection/pull/586) in slot 96. The older recording predates the override. The February view supports the square body, with the exact model and olive finish inferred. The earlier comparison also found Transit, school bus, Fire Truck and Securicar changes. These choices were preserved.

## Limits

The switch checks exercise each bundled row individually. They do not prove every combination, future third-party mod, physical controller sequence or a full campaign. The tests used MSAA off, supported depth textures and silent OpenAL. They checked sound bank data and decoder activity without judging speaker output. An already running mission can finish with its loaded block. Reference-counted models can stay in use and traffic paths are built at world load. The historical photo review remains separate from technical release verification.
