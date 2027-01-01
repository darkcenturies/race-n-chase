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

Opening checks used a separate desktop and silent audio. A III test slot
and a VC PC slot loaded into controllable play. SA wrote and reloaded a
fresh slot using its test pad to open the save menu. That bypasses travel
to a save point. No OpenLCS slot was available for a live reload. Use a
fresh test slot. Later missions, progression after reload, audible output
and visual parity remain unverified. Normal play uses each chapter's own HUD, camera,
models and world. VC and OpenLCS use one librw-vulkan library. III has
its own native Vulkan build and SA uses its hosted Vulkan backend. See
[III rendering limits](../tools/vulkan/README.md). SA rendering features
depend on the installed build inputs. PixelGFX and Flux are excluded from this story build.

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

## Where to make a shared change

| Area | Shared by the four story chapters | Still specific to a chapter or graphics library |
| --- | --- | --- |
| Scene | Road and world pass construction, retained slot ranges and sector spans, transparent order, static corner rejection | Native visible candidates, LOD choice, cull zones, materials and shaders |
| Vulkan | Draw and queue calls, dynamic state filtering, conservative depth kernels | Direct librw and hosted Vulkan use different draw formats, grouping rules and command recordings |
| Streaming | Model lookup, priority scan, nearest sector, wraparound, grouping adjacent archive reads | Dependencies, decompression, resource creation and eviction |
| Vehicles | Spring and damping forces, gear ratios, shifting, drive acceleration, brake bias, contact speed and rebound, friction, wheel locking and tyre slip | Contact detection, special vehicle responses and handling data |
| Traffic | Route search, distance updates, curve velocity, pedestrian heading and sight, following, boarding decisions, door selection and neighbour ordering | Graph layout, lane restrictions, task transitions and animations |
| Mods | Opt-in profile, plugin lifecycle and post-physics world data | Legacy executable-specific hooks, asset replacement and script dialects |
| Campaigns | Script scheduling, bounded mission reads and script layout checks | Individual commands, progression and native save formats |

Each frame uses the current visible entities. The shared scene builder partitions
their slots into road and world ranges, in order. It reuses each block of ranges
only when the new pass mask and block size match. It keeps no entity pointers,
GPU handles, geometry or transforms between frames. Material and transparency
decisions still run on the live objects. Mirrors and new lists reset the handoff.

VC, OpenLCS and SA share a projected occluder test. III keeps its native cull
zones. All four check static geometry at screen corners. This check can reject
an object outside the view. Hiding an object behind a wall requires separate
occlusion information.

The Vulkan backends build depth tiles from earlier opaque geometry in the
current frame. Eligible later draws can be skipped only when the projected
bounds are fully behind valid depth. The direct backend checks rigid geometry
and the actual position calculation. The hosted backend uses its own mesh
and transform buffers. Each preserves the chapter's material programs.
The GPU can reuse a matching command recording while the frame supplies
fresh transforms and draw arguments. This is separate from reusing visible
slot ranges on the CPU.

For streaming and rendering, the shared sector cache keeps rasterized row
intervals. Each hit still visits the current contents of the sectors.
Model and texture search indices retain native lookup order. Rebuild them
when their inputs change. None of these caches replaces the world simulation.

The Vulkan layer tracks state separately for each active recording. Executing
secondary commands invalidates the primary cache. Viewport and scissor can
survive a pipeline switch when every tracked pipeline declares both dynamic.
The chapter draw distances and render settings remain under native control.

Run without a profile to leave shared plugins off. For an explicit selection
use `reGTA.exe --profile NAME` with the menu or add `--chapter KEY`.
See [mod setup and the example](../tools/story/Mods.md). Each plugin is
native code. Only choose profiles you trust.

## Mission execution

The mounted campaign supplies the main script and bounded mission segments
for all four chapters. The interpreter for each format executes commands
against that chapter's native character, vehicle, world, camera, cutscene
and mission systems. SA's optional mission packs and streamed scripts keep
their own loaders. The common command loop runs until the interpreter yields.

The limited startup decoder in `--check` is an offline diagnostic. It can
stop at an unknown instruction even when the story plays. A count of
decoded commands or loaded segments says nothing about campaign completion.

OpenLCS resolves recovery variables and moving objects from script declarations.
SA verifies streamed script bindings and payloads before dispatch. The
classic save readers check script storage and thread ranges before restore.
These checks catch some incompatible saves. They cannot establish that a
later objective or cutscene works.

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

## Optimization references

ModernCore by Softik Inquisitor - https://github.com/xKumorio/ModernCore
Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor).
[CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/).
The local build includes the notice in `support/sa-pc/licenses/ModernCore.txt`.
The shared CPU work adapts indexed search and transform techniques to the
chapter interfaces. The Vulkan implementations use different shaders,
resource formats and command recording. This build does not load the
DirectX 11 ASI.

## Local files

User overrides in the writable mount take priority over supplementary
files. For a known PC font dictionary without the required Latin atlas,
the optional profile rule in `support/vc-pc/fallbacks.tsv` selects the local
alternate atlas only when the original SHA-256 matches. Remove the rule
to keep the original mapping. Accented and non-English text need separate
checks. Support files never replace assets in an original installation.

The older [experimental host](Unified.md) remains separate. The story build
uses the same plugin API and reads explicitly selected profiles from its own
installation. It does not import profiles or run arbitrary ASIs.
