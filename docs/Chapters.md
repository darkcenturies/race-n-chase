# Race’n’Chase chapters

The native chapter build produces one Windows x64 game, reGTA.exe. One
executable owns selection, game startup, the simulation loop and Vulkan
rendering. Chapter folders supply data only. The older experimental host
is a separate build configuration and is excluded from this target.

## Current support

| Chapter data | Shared reads | Playable story |
| --- | --- | --- |
| GTA III PC | SCM, weather, DIR/IMG, text IPL | Opening mission verified |
| Vice City PC | SCM, weather, DIR/IMG, text IPL | No |
| San Andreas PC | SCM, weather, VER2 IMG, text and binary IPL | No |
| Liberty City Stories, converted OpenLCS | SCM, weather, DIR/IMG, text IPL | No |
| Vice City Stories, US PS2 extraction | SCM, compressed weather, cutscene DIR/IMG, world LVZ/IMG | Deferred |

The game lists detected chapters. The Play command requires a compatible
world and mission interpreter. World placement reads do not load meshes,
run AI or execute script instructions. No chapter is converted into SA.
The OpenLCS format uses converted data already on disk. A raw LCS disc
directory requires another format reader.

## Build and verify

Use the Windows x64 prerequisites in [the native Vulkan guide](../tools/vulkan/README.md).
The first build also needs zlib 1.3.1 or later. CMake can fetch a pinned
source dependency, or use a local source tree via RNC_ZLIB_SOURCE_DIR.

```powershell
cmake -S . -B build/chapters -A x64 -DRNC_CHAPTERS=ON -DRNC_NATIVE_VULKAN=ON
cmake --build build/chapters --config Release --parallel 4
ctest --test-dir build/chapters -C Release --output-on-failure
Set-Location build/chapters/engine/src/Release
.\reGTA.exe --check | Out-Host
.\reGTA.exe --chapter iii
```

Open the executable without arguments for the chapter menu. The catalog
in [chapters.json](../tools/chapters/chapters.json) owns chapter names,
discovery hints, layouts and content paths. The [shared menu](Unified.md#run) shows missing and unsupported chapters
in gray. Click a gray cover for instructions or a compatibility explanation.
Keep selector.json, shelf.json and menu.ini beside reGTA.exe. Local covers
go in covers/KEY.png or covers/KEY.jpg. An explicit `--chapter KEY --data FOLDER` selection is temporary.
The game honors previous data-root.txt selections, checks local paths and
does not copy game installations. Keep the installation writable. Saves
for the supported story go under userfiles/KEY/saves. The base engine
still uses a shared video configuration in its installation directory.
Check with a clean save before trying any imported save.

`--check` reads each detected chapter in turn. It validates script ranges,
reads weather tables and sample archive data, and collects object placement
records. It reports the story capability separately. `--survey` also emits
a 256 × 256 density grid per chapter on standard output. Each cell caps at
nine entries. The view trims extreme coordinates and scales each map
independently. VCS records can repeat across sectors and drawing passes.
These counts cannot measure city size, unique objects or number of
playable missions.

## Integration boundary

The [native patch](../src/chapters/game.patch) feeds the same mission
directory and bytes into the classic VM, consumes original ordered archive
records, parses text object transforms, and supplies native sky and ambient
colors. The in-game clock and wheel rotation use shared simulation math.
The active VM has classic script-space and mission-count limits. Preserve
its size checks. Further chapter support requires compatible entity and
collision loading, object mappings, character and vehicle rules, script
commands, audio and save handling. Verify the first controllable objective
and a save round trip before enabling a new story.

The shared content reader is read-only. This configuration does not
package external game data, the optional graphics projects, or legacy
mod packs. The older host's plugin profiles and specialized SA renderer
optimizations have not moved into this build.
