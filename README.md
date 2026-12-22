# Open Beta 1.0

This private Windows x64 package runs GTA III Beta Demo and Story on one native Direct3D 9 player. It requires your own original classic PC installation. Extract it to a new short local directory, keep the two shortcuts at the root and choose the original game directory at first launch. The editions share mod choices and keep separate saves.

## Mod menu

Open **Options → Mod Loader → Modifications**. In the E3 pause menu press **Shift+Esc** to reach the full menu. Automatic refresh is on. The [switch list](switches.csv) records both directions of all 46 Demo and 50 Story entries. The 140 packaged components include the individual members of grouped switches.

**Save first when switching the Demo mission script.** E3 and regular missions use different mission tables. The game asks for New Game confirmation to switch between them in the running process. Toggle back to cancel. All other bundled rows can change without starting a new game.

Ambient Occlusion and E3 Color Filter start enabled and can be switched independently. Leave MSAA off for depth effects. Some switches take a moment to load assets. Vehicles and characters can keep the model they already hold until it streams out. Story loading artwork appears on the next splash. Traffic paths initialize when the world loads.

## Player and map

The supplied jacket is the default with Beta Claude enabled. Select **Claude (Alex)** in Player Setup for the older model. Existing named choices and custom skins remain available. The map restores the entire Trenton building and distance model to retail while keeping the local vegetation. Story includes the switchable credits and ending mix.

## Sources and evidence

- The [Collection source](https://github.com/darkcenturies/race-n-chase-collection/tree/926ff0d8e54ec8496d12971f728299d815f85bde) owns the [engine integration and packaging](https://github.com/darkcenturies/race-n-chase-collection/blob/926ff0d8e54ec8496d12971f728299d815f85bde/docs/OPEN-BETA.md), map, profile and private assets. The [map ledger](https://github.com/darkcenturies/race-n-chase-collection/tree/926ff0d8e54ec8496d12971f728299d815f85bde/assets/editions/iii-beta/open-map) contains 382 historical reference records, 81 building decisions, measurements and the vehicle audit. [Workshop](https://github.com/darkcenturies/gta-workshop/pull/204) has the reusable mapping and comparison methods.
- [Source lock](source-lock.json) pins the build and Workshop dependency separately from the later methods return. [Manifest](manifest.json) records each of the 1,929 archive files. The archive itself stays outside Git. [Mount checks](mounts.json) cover the review machine's selected source data, including explicit nulls for removed overrides.
- [Verification](QA.md) records runtime observations, historical checks and limits. A successful smoke test does not constitute a complete campaign playthrough or historical sign-off.

## Recheck or assemble

Use Python 3.11 or newer. Run `python -B verify.py <tested-archive.zip>` to verify the exact ZIP, all files and its directory entries. Add `--session <qa-extraction>` after exercising the isolated profiles using the Collection verification command. The session check is specific to the reviewed base game and its resolved HUD assets.

For a local rebuild, use a clean worktree for the locked Collection revision with Git LFS populated and set GTA_WORKSHOP to the checkout at the pinned revision. Use the approved integrated player binary, the reviewed installed Collection, the x64 VC runtime directory and third-party notices. The pinned Collection's build guide covers native preparation. A newly compiled player may have different bytes and needs a fresh review and lock.

```powershell
./build.ps1 -Source $source -Collection $install -Player $player -OutputZip $zip -Runtime $crt -Notices $notices -CheckOnly
```

Omit `-CheckOnly` to create a new private ZIP. The repack check allows regenerated Windows shortcut metadata and ZIP timestamps. It verifies both shortcut targets and profile arguments. The tested build's exact bytes remain pinned separately.
