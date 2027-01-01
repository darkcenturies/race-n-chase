# Experimental Windows game host

Build this separately from a normal Race'n'Chase installation. This is a local engine-development configuration. It does not update or replace Open Beta, Demo, Retail, custom presets or the updater. Keep your original game folders installed. The repository does not supply game data or prebuilt players.

## Run

Open `reGTA.exe` and click a cover to play. Move the mouse, use the wheel or press Left and Right to browse. Up and Down move between menu options. Enter selects and Esc or right-click goes back. Click the profile name or use Tab to cycle profiles. The first Xbox controller supports the D-pad, A, B, Y for folders and shoulder buttons for profiles.

Gray covers still open setup help. Choose Folder checks an existing installation and remembers it after validation. If the matching player is missing, install that player as well. F or Game Folder lets you change a path later.

Keep `shelf.json` alongside `selector.json`. The [layout](../tools/unified/shelf.json) defines the canvas, labels, colors, sprite sources, glyph order and advances. The default reads the menu fonts from a detected converted Liberty City Stories installation and the cursor from III. The selector loads the configured cursor and its shadow as one native pointer. Mouse motion within a cover does not repaint the page. Keyboard and controller input hide the pointer until the mouse moves again. The selector caches scaled covers and labels and redraws when the selection changes. It runs before a game renderer starts, so the gameplay frame limiter does not control this screen. The sounds section maps each event to the left channel of a stereo pair in the local III audio/sfx.sdt and audio/sfx.raw bank. Set volume to 0 for silent navigation. Without those files the menu works silently. System fonts and pointer work without the texture dictionaries. Supply local front covers as `covers/KEY.png` or `covers/KEY.jpg` beside the executable, using the keys from the selector. The menu can also read existing Steam library images for configured app IDs. Without artwork a title remains selectable. Game assets stay local.

Mods Off skips optional reGTA profiles and leaves your saved settings alone. Hold Shift while choosing a game to change its folder. A saved choice takes priority. For GTA III the host then reads the existing Game/DataPath preference, including packages from updater history. It checks familiar game folder names beside the host, under Games in your user profile and in Steam libraries. More than one valid candidate in the fallback search requires a choice. The original game's executable is never a player module.

```powershell
.\reGTA.exe --list
.\reGTA.exe --game iii --check
.\reGTA.exe --game sa
.\reGTA.exe --game vc --data "D:\Games\Grand Theft Auto Vice City"
```

`--check` validates the data layout and any selected profile files. It does not load a player or write a selection. The selector checks for a player file, while startup verifies the module version and game ID. Use a writable directory. Each player owns a separate folder below `userfiles`. Converted and disc-based Liberty City Stories use different folders and saves. The GTA III player also stores video settings under its own engine directory.

| Title | Input | Runtime |
| --- | --- | --- |
| III | Classic PC | Hezkore with Extended and Race'n'Chase, in process |
| Vice City | Classic PC | [reVC Vulkan](../tools/unified/vc/README.md), in process |
| San Andreas | Classic PC | reSA with its own hosted Vulkan backend, in process |
| Liberty City Stories | Converted OpenLCS layout | reLCS Legacy, in process |
| Liberty City Stories and Vice City Stories | Extracted supported US PS2 data | [Separate native players](../tools/unified/stories/README.md) |

The host shares discovery, data validation, startup, plugin dispatch and per-game paths. The game modules still own their render loops, scripts, physics, timing, effects and controls. The III and VC Vulkan builds use the same librw-vulkan revision. The SA port uses a different rendering interface. Its optional optimizations do not automatically apply to other games. Native Vulkan III currently omits several D3D9 effects. See [renderer limits](../tools/vulkan/README.md). Visual parity, save compatibility and full campaign completion require separate testing.

## Build and add modules

1. Follow [the native Vulkan build](../tools/vulkan/README.md) with Visual Studio x64, Windows SDK including C++/WinRT and a separate build directory. The host uses C++20. Build the default target to stage GTA III and compile both Stories bridges. The normal project configuration remains independent. If building the alternate D3D9-based III module for comparison, supply a compatible x64 DXVK d3d9.dll at `engines/iii/renderers/vulkan/d3d9.dll`.
2. Build the [VC module](../tools/unified/vc/README.md) separately, then place its complete `engines/vc` output under the host. The converted LCS adapter uses the same file and plugin bridge with a different game ID. Use [the OpenLCS build](../tools/unified/openlcs/README.md) and its `engines/openlcs` output.
3. For SA, run `python tools/unified/prepare_sa.py PATH_TO_SOURCE` in a disposable Windows port build using [reSA 8fcf1fc5](https://github.com/Polarrrris/reSA/tree/8fcf1fc51feed9c9c0913f52df0581d160cf8e42) before configuring. It changes the entry point, adds a frame callback and turns the MinGW gta_sa target into a player module. Build with SDL2, OpenAL and Vulkan. Place player.dll, SDL2.dll, OpenAL32.dll and notices in `engines/sa`. This adapter is independent of any optional private rendering experiments. Do not copy game scripts or maps from another title.
4. Follow the [disc player staging instructions](../tools/unified/stories/README.md) for the two original Stories layouts. Tools and upstreams have separate terms. Check redistribution rights independently. Keep local builds out of release packages.

## Profiles and shared mods

Keep the staged selector.json, profiles and render folders alongside the host.
The [selector](../tools/unified/selector.json) supplies labels, display order,
detection hints and legacy profile names. Keys identify existing player and
save folders. Preserve those keys and numeric player IDs.

| Selection | What runs |
| --- | --- |
| Mods Off | No added plugin, filter, frame cap or presentation relay |
| Frame report | Reports engine callbacks and available world updates |
| Shared | Frame report plus Vulkan command filtering and limited draw batching |
| FusionFix 120 | Uses the x64 FusionFix ASI frame limit preset and writes a report |

These profiles leave the image alone. PixelGFX and Flux are deferred.
When updating an older development build, retire its unmodified Colour and
glow profile. The new layer has no shader for that profile. Keep custom
work separate from the supplied profiles.

See [Vulkan settings and restrictions](../src/unified/render/README.md).
Command filtering and batching add CPU work. Measure matched scenes before
claiming a speed improvement. The shared layer can combine consecutive
compatible draws. It has no scene graph, depth culling or retained replay.
The experimental SA rendering paths remain specific to that player.

The [profiles](../tools/unified/profiles) are plain folders. To customize one,
copy its folder including its mods under a new name. Edit profile.ini, then
reopen the selector. No rebuild is needed. A minimal example follows.

```ini
[plugins]
mods/FrameReport.dll=1
mods/Disabled.dll=0

[timing]
logic_hz=30
max_steps=2
fps_limit=0

[render]
file=render.ini
```

All sections are optional. Use only trusted x64 plugins. The loader reads
enabled entries in file order and stops them in reverse order. A disabled
entry need not exist. Paths must stay inside the selected profile and cannot
use links or junctions. A missing enabled plugin fails the launch. A plugin
whose declared mask excludes the active game is skipped. Use the original
settings option to bypass all profiles. Profiles share the selected player's
existing user directory. The supplied plugin adds uniquely named text
reports under `userfiles/<player>/reports`.

The optional fixed-step clock follows the bounded catch-up approach in
Hezkore's CTimer. Set logic_hz and max_steps together. Plugins read the number
of steps due and the interpolation fraction on each callback. This is elapsed
wall time including menus. It does not replace world simulation or determine
whether a game is paused. fps_limit sets an optional Vulkan submission ceiling
for the presenting thread. A value of zero leaves pacing to the game.

## Shared plugin API

The [player interface](../src/unified/RncPlayer.h) uses fixed-size fields
and borrowed pointers across the MSVC and MinGW boundary. The
[C plugin API](../src/unified/mods/RncPluginApi.h) lets the same Windows x64
DLL or ASI exporting `RncQueryPlugin` receive session directories, profile
settings and frame callbacks. Check the session size before reading optional
fields. The [world snapshot](../src/unified/RncWorldState.h) is read-only
and valid during the callback. Check the pointer and flags before using it.

| Player | Available to plugins |
| --- | --- |
| III, VC, SA, converted OpenLCS | Completed simulation ticks, game time, player position and velocity, vehicle model and mission activity |
| Disc players | Sampled player position and game time when reported by the child |

Use the player's own units and model IDs. A position-only sample can lag.
Missing fields are unknown. The games still run their own vehicle physics
and mission scripts. The VC and converted OpenLCS builds scale door swing
and damping by the simulation timestep.

The [FusionFix example](../tools/unified/profiles/FusionFix%20120/profile.ini)
selects one enabled provider with `fps_provider` and `fps_preset`. The
adapter reads the existing x64 module's frame limit through `FrameLimit`.
It does not run other ASI features. Classic 32-bit plugins, executable
patches and arbitrary ASI entry points are unsupported.

The in-process players call plugins at their own engine hooks. The two
[disc bridges](../tools/unified/stories/README.md) deliver a callback in the
host for each successful or suboptimal Vulkan present call in the child.
Notifications can be queued. Callback intervals include loading or menus
when callbacks run and may differ from both game ticks and GPU frame
times. Reports include median and tail intervals. They cannot establish
gameplay speed or display refresh.

```powershell
.\reGTA.exe --game vc --profile Shared --check
.\reGTA.exe --game vcs --profile "Frame report"
.\reGTA.exe --game iii --plugin "D:\My plugins\example.dll"
```

The direct plugin option takes one absolute path, checks the game mask
strictly and cannot be combined with a profile. The [example](../tests/unified/mods/Example.c)
requires a fresh user directory and refuses to replace its log.
