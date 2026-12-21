# Open Beta 1.0 RC1

Private Windows x64 build for GTA III Beta Demo and Story. Both use native Direct3D 9, one player, the R31 map and one shared mod preset. Story and Demo keep separate saves. The archive requires an original classic PC installation. Extract to a new short local directory and keep both shortcuts at its root. Choose the original game directory at first launch.

## Mod menu

Automatic refresh is enabled. The [full switch list](switches.csv) shows which settings apply in process and which need a new session. The restart arrow shows a selection that has been saved for the next launch. Demo applies 14 of its 41 entries live. Story applies 16 of 44. Every switch was exercised in both directions in the game. The all-mod live requirement is still open, so this build remains a candidate.

The player reloads the interface artwork, menu textures and handling data from previously prepared variants. Some effects become visible when the game requests that asset again. Vehicles can cache physical attributes when they spawn. Story art changes on the next numbered splash. MSAA and device support affect depth options. Running scripts, map collision, path graphs and loaded models need a safe way to release and restore their active state. A file watcher cannot do that work by itself.

## Sources and evidence

- The [Collection source](https://github.com/darkcenturies/race-n-chase-collection/tree/5a150f7b9ca3eaa5ba693ec585d6ad53bbbcc575) owns the [engine integration and packaging](https://github.com/darkcenturies/race-n-chase-collection/blob/5a150f7b9ca3eaa5ba693ec585d6ad53bbbcc575/docs/OPEN-BETA.md), map, profile and private assets. The [map ledger](https://github.com/darkcenturies/race-n-chase-collection/tree/5a150f7b9ca3eaa5ba693ec585d6ad53bbbcc575/assets/editions/iii-beta/open-map) contains 382 historical reference records, 81 building decisions, measurements and the vehicle audit. [Workshop](https://github.com/darkcenturies/gta-workshop/pull/204) has the reusable mapping and comparison methods.
- [Source lock](source-lock.json) pins the build and Workshop dependency separately from the later methods return. [Manifest](manifest.json) records each of the 1,919 archive files. The archive itself stays outside Git. [Mount checks](mounts.json) cover the review machine's selected source data, including explicit nulls for removed overrides.
- [Verification](QA.md) records runtime observations, historical checks and limits. A successful smoke test does not constitute a complete campaign playthrough or historical sign-off.

## Recheck or assemble

Use Python 3.11 or newer. Run `python -B verify.py <tested-archive.zip>` to verify the exact ZIP, all files and its directory entries. Add `--session <qa-extraction>` after exercising the isolated profiles using the Collection verification command. The session check is specific to the reviewed base game and its resolved HUD assets.

For a local rebuild, use a clean worktree for the locked Collection revision with Git LFS populated and set GTA_WORKSHOP to the checkout at the pinned revision. Use the approved integrated player binary, the reviewed installed Collection, the x64 VC runtime directory and third-party notices. The pinned Collection's build guide covers native preparation. A newly compiled player may have different bytes and needs a fresh review and lock.

```powershell
./build.ps1 -Source $source -Collection $install -Player $player -OutputZip $zip -Runtime $crt -Notices $notices -CheckOnly
```

Omit `-CheckOnly` to create a new private ZIP. The repack check allows regenerated Windows shortcut metadata and ZIP timestamps. It verifies both shortcut targets and profile arguments. The approved candidate's exact bytes remain pinned separately.
