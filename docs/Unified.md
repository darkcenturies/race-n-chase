# Experimental Windows game host

Build this separately from a normal Race'n'Chase installation. This is a local engine-development configuration. It does not update or replace Open Beta, Demo, Retail, custom presets or the updater. Keep your original game folders installed. The repository does not supply game data or prebuilt players.

## Run

Open `reGTA.exe` and select a title. Hold Shift while choosing a game to change its folder. A saved choice takes priority. For GTA III the host then reads the existing Game/DataPath preference, including packages from updater history. It checks familiar game folder names beside the host, under Games in your user profile and in Steam libraries. More than one valid candidate in the fallback search requires a choice. The original game's executable is never a player module.

```powershell
.\reGTA.exe --list
.\reGTA.exe --game iii --check
.\reGTA.exe --game sa
.\reGTA.exe --game vc --data "D:\Games\Grand Theft Auto Vice City"
```

`--check` validates the data layout only. It does not load a player or write a selection. The selector checks for a player file, while startup verifies the module version and game ID. Use a writable directory. Each player owns a separate folder below `userfiles`. Converted and disc-based Liberty City Stories use different folders and saves. The GTA III player also stores video settings under its own engine directory.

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

## Shared plugin API

[The player ABI](../src/unified/RncPlayer.h) crosses the MSVC and MinGW boundary using fixed-size fields and borrowed pointers. It loads a single module per process. [The C plugin API](../src/unified/mods/RncPluginApi.h) lets one Windows x64 DLL declare supported game IDs, read the session directories, receive frame callbacks and release its state. Frame callbacks can include menus and cutscenes. They are neither simulation steps nor a GPU benchmark. Existing ASI, modloader and PixelGFX binaries have different interfaces.

Use only a trusted plugin. There is no folder scan for plugins. The [example](../tests/unified/mods/Example.c) writes a new rnc-example.log to a clean user directory and refuses to replace it.

```powershell
.\reGTA.exe --game iii --plugin "D:\My plugins\example.dll"
```

Separate-process Stories builds do not receive frame callbacks. Do not pass plugins to those builds. A game rendered in one scene is not evidence that every mod, control or mission works.
