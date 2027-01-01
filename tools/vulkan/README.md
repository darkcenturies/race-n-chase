# Experimental native Vulkan for GTA III

The opt-in build keeps the Win64 controller, window and clean GTA III gameplay
code. SDL2 wraps the existing game window and provides the Vulkan surface.
The driver supplies `vulkan-1.dll`. The engine links the Vulkan implementation
of librw's GL3 API. No DXVK installation or Vulkan SDK is required.

Use a separate build directory, Visual Studio x64 with C++ support, CMake
3.21 or newer and Python 3.9 or newer. From the repository root in PowerShell

```powershell
cmake -S . -B build/native -A x64 -DRNC_UNIFIED=ON -DRNC_NATIVE_VULKAN=ON
cmake --build build/native --config Release --parallel 4
ctest --test-dir build/native -C Release --output-on-failure
```

The host is `build/native/unified/Release/reGTA.exe`. Supply your own classic
PC data directory with `--game iii --data "PATH_TO_GTA_III"`. Leave the
`engines/iii` directory and its dependencies together. A plain engine build
can omit `-DRNC_UNIFIED=ON`. The default build still uses the original
D3D9 backend. Configure it in a different directory.

## Scope

This renderer applies to the GTA III player only. It supports the standard
raster and scene paths. D3D9-specific PixelGFX services, Neo custom
pipelines, the alternate world pass, live particle texture replacement,
depth-based ambient occlusion, pause blur and screen droplets are unavailable.
Screen effects, trails, player preview depth, window resizing and visual parity
need in-game review. The Open Beta launcher, ASI packs and their QA mode
are intentionally excluded from this experimental configuration.

## Build inputs and checks

[The pinned archives](pins.json) cover
[Polarrrris librw-vulkan](https://github.com/Polarrrris/librw-vulkan/tree/0cc4af5669523418999f9d46f13a497468c9f3fd),
[SDL2](https://github.com/libsdl-org/SDL/releases/tag/release-2.32.10) and
[glslang](https://github.com/KhronosGroup/glslang/tree/16.1.0).
CMake verifies the archives and stages notices in `licenses/native-vulkan`
beside the player. The Python step adapts only files under the build directory.

To check the renderer independently of performance, use `dumpbin /dependents`
on the GTA III player DLL. Expect `vulkan-1.dll` and `SDL2.dll` with no
`d3d9.dll` dependency. Verify gameplay separately with a frame capture.
An import list cannot confirm that a frame was rendered.
