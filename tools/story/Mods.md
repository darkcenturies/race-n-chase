# Shared story mods

The Windows x64 Chapters build has one opt-in native plugin service for
GTA III, Vice City, San Andreas and Liberty City Stories using OpenLCS data.
Each story supplies a snapshot after physics. The same service calls the
selected plugins once per completed simulation update. This path does not
cover the exploration preview or Vice City Stories.

## Choose a profile

Launch without `--profile` to leave the shared plugins off. A profile is a
named folder under `profiles` next to `reGTA.exe`. The loader reads
`profile.ini` in the selected folder and only opens enabled entries.
It never scans the original game data for code. This selection is separate
from the chapter's built-in compatibility settings.

The [World report example](examples/World%20report/profile.ini) runs the
existing [FrameReport plugin](../../src/unified/telemetry/FrameReport.cpp).
For a local test build, create this layout in a writable installation.

```text
reGTA.exe
profiles/
  World report/
    profile.ini
    mods/
      FrameReport.dll
```

Copy the example INI and build the plugin from the repository root in an
x64 Visual Studio developer shell. The commands below assume the local
output layout in the [story build instructions](README.md).

```powershell
$profileDir = "build/story-game/profiles/World report"
New-Item -ItemType Directory -Force "$profileDir/mods"
Copy-Item "tools/story/examples/World report/profile.ini" $profileDir
cl /nologo /std:c++17 /EHsc /O2 /MT /LD src/unified/telemetry/FrameReport.cpp /Fo:build/FrameReport.obj "/Fe:$profileDir/mods/FrameReport.dll" /link /IMPLIB:build/FrameReport.lib
```

From the installed game directory, this command starts Vice City with the
report enabled.

```powershell
.\reGTA.exe --chapter vc --profile "World report"
```

The other story keys are `iii`, `sa` and `lcs`. After a normal exit, look in
`userfiles/<chapter>/settings/reports` for the report. Check `game_id`,
`player_seen`, `world_ticks`, `mission_ticks`, `vehicle_ticks` and `complete`.
The plugin's timing fields measure simulation callback intervals. Use a
separate presentation measurement for rendered FPS.

## Plugin contract

Only enable trusted x64 code. A DLL or ASI runs with the game's Windows
permissions. The loader checks its architecture and required export before
loading. This check cannot establish that the code is safe.

- Implement the C ABI in [RncPluginApi.h](../../src/unified/mods/RncPluginApi.h).
  Export `RncQueryPlugin` directly. Advertise the supported chapter IDs in
  the descriptor's game mask. Other chapters skip that plugin's start callback.
  Renaming a legacy ASI does not implement this interface.
- List relative paths under `[plugins]`. Use `=1` to enable or `=0` to skip.
  Entries run in file order. Already started plugins stop in reverse order,
  including when a later plugin fails. Missing enabled files and invalid
  paths fail the selection. Links and paths outside the profile are rejected.
- Read [RncWorldState](../../src/unified/RncWorldState.h) only inside a
  callback after checking both size fields. Position and velocity use the
  chapter's own units. Vehicle model IDs belong to the selected content.
  Check the player and vehicle flags before interpreting those fields.
  Never retain pointers after stop.
- The optional `logic_hz` and `max_steps` pair under `[timing]` provides
  a bounded plugin clock based on elapsed callback time. It does not change
  world simulation speed. Renderer settings and presentation limits require
  separate renderer support.

The service shares plugin selection, state, timing and lifecycle. Original
game-specific hooks and memory addresses are outside this API.
