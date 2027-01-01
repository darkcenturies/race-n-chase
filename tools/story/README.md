# Chapters story link for Windows x64

This is a local integration build. Start with the [Chapters base](../../docs/Chapters.md)
in a clean tree and its Release MSBuild link log. Use matching source and
object revisions. The tested toolchains are MSVC 18 and LLVM-MinGW
20261215 x64 UCRT. Use build paths without spaces for Ninja.

1. Prepare the [VC](../unified/vc/README.md) and
   [OpenLCS](../unified/openlcs/README.md) Release builds in the default
   work folders. Keep their extracted sources and Ninja object files.
2. Follow the [SA source preparation](../../docs/Unified.md) in
   `build/unified-sa/source`. Configure its `port/linux` with CMake and Ninja
   in `build/unified-sa/build`, using the same LLVM-MinGW, x86_64, SDL2,
   OpenAL, Vulkan on and the matching hosted Vulkan source tree. The test
   configuration used null movie and user track backends. Renderer features
   such as batch replay depend on those external sources. This repository
   does not supply them or reproduce a particular third-party runtime.
3. In an x64 Visual Studio developer shell, set LLVM_ROOT to the LLVM-MinGW
   root and SA_RUNTIME to the local dependency directory containing OpenAL
   Soft 1.24.3 and its companion licenses. Use a disposable output directory.

```powershell
python -B tools/story/story_link.py --base build/chapters --llvm "$env:LLVM_ROOT"
Copy-Item -Recurse build/chapters/engine/src/Release build/story-game
python -B tools/story/stage.py build/story-game --sa-runtime "$env:SA_RUNTIME"
```

The base build alone does not include the additional interpreters.
The link step recompiles native service bindings in a scratch directory,
rebuilds OpenLCS against VC's graphics headers, scopes native symbols
and defers world initialization until selection. It consumes object files,
not the adapters' DLLs. It expects standard x64 COFF, the tested Ninja
layout and a Release link log. Use `--relink` only after a full successful
link with unchanged object inputs and patches. Rebuild the base if its
own dependencies change. Rebuilding the base alone replaces its executable.

The staging command checks the audio runtime hash, copies supplementary
data and notices, and replaces the executable in the staging directory.
Do not distribute locally supplied files. It does not import saves,
game installs, campaign scripts, ASIs or player modules.

Verify the file survey and the opening objectives using the staged executable.
`RNC_CHAPTER_TRACE=1` adds periodic world observations on standard error for
the three additional formats. Script reads and handoff events use standard
output. Test the menu with and without local selection overrides. Preserve
each profile's saves. Check actual objective changes as well as script reads.

See [optimization coverage](OptimizationCoverage.md) for the differences
between the shared code and the upstream rendering and simulation paths.

## Shared engine checks

The Release link compiles each common implementation file once with
MSVC. It binds the original simulation services through a C-compatible
table, uses native compiler flags for each chapter and rejects missing
references or duplicate definitions for the required common operations. The
classic box test remains separate from the sphere test used by all four.
Use a full link after changing bindings or any of their headers. A change
confined to a core implementation file can use the existing relink option.

The link routes references in private copies of both librw archives and
the hosted renderer to [one Vulkan implementation](../../src/chapters/core/VulkanCommands.cpp).
It checks the recording, indexed draw, submit and present references before
linking. When upgrading a backend, review new dynamic state setters and
device function pointers. A setter that bypasses this code must invalidate
any conflicting cached value or disable reuse of that state.

The shared [mod service](Mods.md) is off by default. Check the same example
DLL on all four with a new user directory for each. Compare callbacks with
world updates, confirm vehicle and mission observations, then check shutdown
and the default profile separately. Pass each completed vehicle and mission
report to `check_core.py` with a separate `--report PATH` argument.

Run the simulation tests independently of game files and check an existing
link from the repository root.

```powershell
cmake -S tests/chapters/core -B build/core-tests -A x64
cmake --build build/core-tests --config Release
ctest --test-dir build/core-tests -C Release --output-on-failure
python -B tools/story/check_core.py
```

With RNC_CHAPTER_TRACE=1, the common functions also report powers of two
on standard output. Pass one captured log per chapter to check_core.py to
require repeated execution of the shared tick, script scheduler, command
dispatch, clock, motion, wheels, visibility, vehicles, routing, streaming,
transparent ordering, mod dispatch, Vulkan draws, queue submission and
presentation, contact response, pedestrian updates, visibility rejection
tests, scene construction and range reuse. Confirm the binary
hash, window ownership, actual input and changed objective separately.
The counters group related calls. They do not measure frame rate, exact
per-function coverage or overall engine completion.

For an outdoor run with the optional features enabled, pass the captured
log as `--direct PATH` or `--hosted PATH` to `check_core.py`. Hosted checks
also need rate logging. These stricter checks require real multi-draws,
GPU command reuse, depth rejection and sector reuse. Leave the log as a
positional argument when checking the basic path on unsupported hardware.

The trace separates model searches and index rebuilds, sector reuse,
geometry queueing, indirect batches, new GPU recordings, replays and
completed frames containing depth tests or rejections. Hosted Vulkan
reports batches and replay through its own rate log. Depth counters count
frames, not objects. Check a camera with moving objects, a menu transition
and a cleared depth buffer before drawing conclusions from a counter.

Keep the per-slot pending draw count in ordinary CPU memory. The direct
depth buffer code publishes the count with a store after each successful
append. Reading it back per mesh can stall on uncached mapped memory.
The indirect argument allocation prefers host-cached coherent memory and
falls back to any compatible coherent type. Read the GPU counters only
after the slot fence completes.

The direct Vulkan path supports controlled comparisons with
`RNC_DISABLE_GPU_BATCH=1`, `RNC_DISABLE_GPU_REPLAY=1` or
`RNC_DISABLE_HIZ=1`. The hosted depth switch is `RESA_NO_HIZ=1`.
Unset the variables for normal play. Diagnostics in classic builds that
enable script logging require `RNC_SCRIPT_LOG=1`. Writing per-command
logs during a timed run can dominate frame time.

OpenLCS reuses the prepared VC fixed clock and render pose helpers in
uncapped gameplay. Check camera cuts, cutscenes, menus, pause, replay
and entry into a vehicle. Count world ticks independently of GPU presents.
Run the two windowless GPU fixtures from an x64 MSVC developer shell
with the same Vulkan headers and loader as the base build.

```powershell
python -B tests/chapters/OcclusionDepthTests.py --base build/chapters
python -B tests/chapters/test_vk_batch.py --base build/chapters
python -B tests/chapters/test_scriptlogging.py
python -B tests/chapters/test_fixedplay.py
```

## Inspect native campaign saves

```powershell
python -B tests/chapters/test_story_saves.py
python -B tools/story/check_saves.py --install build/story-game --require-all
python -B tools/story/check_saves.py --chapter vc PATH_TO_TEST_SLOTS
```

The inspector only reads files. It checks container structure, checksum and
selected native fields. A missing slot is not a pass. VC and OpenLCS can use
identical filenames for incompatible records. Keep their folders separate.
Use the chapter-specific command for a custom user directory. To establish
playability, reach a legal save point, save into an empty test slot, quit,
reload in a fresh process and verify the character, objective and progress.

## Check the installed campaign data

```powershell
python -B tests/chapters/test_story_campaigns.py
python -B tools/story/check_campaigns.py --install build/story-game --lcs-source PATH_TO_OPENLCS_SOURCE
```

This checks local PC data, size limits, mission ranges and leading GOSUB
destinations. It also checks the streamed script archive against the SA
script table and version bytes. Use `--save KEY=FILE` to check a slot
against the mounted script layout. The optional OpenLCS source check compares
saved globals and door recovery bindings against the installed script.
Use `--data KEY=ROOT` for ambiguous folders. The checker cannot determine
whether later instructions, actor behaviour or mission objectives work.

## Compare a pair of gameplay runs

```powershell
python -B tests/chapters/test_scene_bench.py
python -B tools/story/scene_bench.py --pair KEY BEFORE_DIR AFTER_DIR --json
```

Repeat the pair option for every chapter. Each directory must contain the
isolated test's staged game, watch file, verified executable hash, frames.csv
and quarter-size raw frames from the Vulkan presentation observer. Use an
unchanged camera, renderer, driver settings, time of day and draw distance.
Inspect the actual gameplay image, control handoff, background jobs and
presentation mode before accepting a pair. A menu can produce valid timing
records. A different game can have a different presentation mode even with
vertical sync disabled.

The six seconds preceding the first capture exclude readback waits. Median
FPS uses individual successful presentation intervals. Throughput divides
interval count by elapsed interval time. The 99th percentile reports slow
frame times. The maximum retains isolated hitches. If the run contains
competition.txt, the analyzer estimates overlap from the last timestamps of
the observer and the desktop monitor with a one-second margin. Exclude
contested windows from comparisons. Check the images and logs separately.
These metrics describe application presentation calls. Measure
simulation progress and visible refresh separately. The optional trace names
`gpu_group` and `material_batch` count avoided state commands and combined
descriptor binds. Check `geometry_batch` for direct multi-draws and
`gpu_replay` for secondary command reuse. The pair checker compares saved
display and graphics settings, including repeated keys, in each profile.
It cannot verify an unsaved runtime override or a matching camera by itself.
