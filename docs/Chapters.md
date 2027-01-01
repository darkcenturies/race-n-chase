# Race’n’Chase chapters

The Windows x64 story build runs one reGTA.exe. Open it, choose an
installed chapter, then choose **Play story** and start a new game from
its menu. Exit and reopen the game to change chapters. No player DLL,
external game executable or map conversion to another game is required.
Use the original PC files for III, Vice City and San Andreas. Liberty
City Stories needs an existing OpenLCS conversion.

## Current support

| Chapter data | Story build, opening checks |
| --- | --- |
| GTA III PC | Bridge opening and first controllable objective |
| Vice City PC | Opening, player control, car entry and driving |
| San Andreas PC | Opening, player control, bicycle and pedalling prompt |
| Liberty City Stories, converted OpenLCS | Car entry, passenger and safehouse objective |
| Vice City Stories, US PS2 extraction | Data survey only, deferred |

These are opening checks. Later missions, imported saves, save reloads,
audible output and visual parity across the campaigns remain unverified.
Test on a fresh slot. Normal play uses each chapter's own HUD, camera,
models and world. VC and OpenLCS use one librw-vulkan library. III has
its own native Vulkan build and SA uses its hosted Vulkan backend. See
[III rendering limits](../tools/vulkan/README.md). SA rendering features
depend on the installed build inputs. Neither PixelGFX nor Flux is required.

## Optional exploration

Use `--chapter KEY --explore` to walk through the installed city's outdoor geometry
in first person. Use WASD to move, Shift to run, the mouse or arrows to look,
R to reset and Esc to exit. Home loads the first decoded character position
where one is available. This was verified in the PC Vice City and San Andreas
scripts. OpenLCS creates its character later in a mission.

Exploration loads local IDE definitions, IPL placements, DFF meshes and TXD
textures into one shared Vulkan scene. It reads a secondary interior archive
when present. Ground, wall and ceiling tests use visible triangles. Decorative
surfaces may block a path or support a character. Gaps, missing textures and
incorrect LODs are possible. Authored collision data, water, interiors, traffic,
pedestrians, vehicles, story events, game audio and saving are outside this mode.
The shared controls and movement settings live in the catalog. Removing an
explore entry disables that starting point without rebuilding. OpenLCS uses
converted data already on disk. A raw LCS disc needs a separate format reader.

## Shared simulation

The story link builds [one copy of the simulation code](../src/chapters/core)
and connects the four native world layouts to it. Change common frame order,
script scheduling, clock progression, sky blending, wheel rotation, rigid-body
math or camera-plane tests in that directory. Chapter sources expose the
native objects, timing and side effects required by those functions.

The same live simulation tick orders the clock, weather, scripts, collisions,
population, weapons, world processing, camera, lighting and traffic. It
controls cutscene and replay gates. Loading and pause checks remain at
the entry to that tick. Camera timing, including a separate render-time
camera update where required, stays with the chapter. The shared script
scheduler remembers the following thread before running the current one.
Zero wake time runs immediately. For other waits shorter than half the
32-bit millisecond range, a deadline across timer rollover remains valid.

The native services still contain substantial separate code. Examples include
pathfinding, AI tasks, contact resolution, suspension, streaming, individual
script instructions, saves and graphics backends. A change to one of these
services still needs integration with each applicable implementation.

## Mission execution

The mounted campaign supplies the main script and bounded mission segments
for all four chapters. The interpreter for each format executes commands
against that chapter's native character, vehicle, world, camera, cutscene
and mission systems. SA's optional mission packs and streamed scripts keep
their own loaders. The common command loop runs until the interpreter yields.

The limited startup decoder in `--check` is an offline diagnostic. It can
stop at an unknown instruction even when the story plays. A count of
decoded commands or loaded segments says nothing about campaign completion.

## Build and verify

Use the Windows x64 prerequisites in [the native Vulkan guide](../tools/vulkan/README.md).
The base target provides III and the exploration viewer. To add the other
stories, finish the [story link and staging steps](../tools/story/README.md)
after building and testing the base target. The first build also needs zlib 1.3.1 or later. CMake can fetch a pinned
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
for each story go under userfiles/KEY/saves. The base engine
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

## Local files

User overrides in the writable mount take priority over supplementary
files. For a known PC font dictionary without the required Latin atlas,
the optional profile rule in `support/vc-pc/fallbacks.tsv` selects the local
alternate atlas only when the original SHA-256 matches. Remove the rule
to keep the original mapping. Accented and non-English text need separate
checks. Support files never replace assets in an original installation.

The older [experimental host](Unified.md) remains separate. Its plugin
profiles and arbitrary ASI compatibility are outside this build.
