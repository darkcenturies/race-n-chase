# FulGer startup reference

Compare [FulGerNet Beta III v0.2.0](https://github.com/FulGerNet/III-beta/tree/6b17b7497b71ad087fc00be7f2267d2bc306eaa3) with the [startup gate](QA.md#startup-gate) on the same PC. Use the pinned [Hezkore librw](https://github.com/Hezkore/librw/tree/e5e485b345b34557d5a4ae6020eaf848503edea4) submodule. Keep the checkout, generated overlay, local game files, player and reports outside this repository. The harness neither downloads assets nor prepares a distributable game.

## Instrument a disposable checkout

From this repository, set `$source` to a clean local reference checkout with its submodule, `$overlay` to a new directory and `$build` to an external build folder. Choose the same height before generating the overlay and running both tests. The default is 540. Both public harnesses support 720 and 1080. The reference also accepts 1440 when testing a player that supports it. Rebuild the reference after changing resolution.

```powershell
$env:BETA_VERIFY_HEIGHT = '1080'
python -B -m mods.open_beta.verify_fulger instrument --source $source --overlay $overlay
Copy-Item -Path "$overlay\*" -Destination $source -Recurse -Force
cmake -S $source -B $build -A x64 -DLIBRW_PLATFORM=D3D9 -DRE3_AUDIO=OAL -DRE3_VENDORED_LIBRW=ON
cmake --build $build --config Release --target re3
```

The [upstream CMake project](https://github.com/FulGerNet/III-beta/blob/v0.2.0/src/CMakeLists.txt) needs OpenAL and mpg123 development libraries. If CMake cannot find them, set `OPENAL_INCLUDE_DIR`, `OPENAL_LIBRARY`, `mpg123_INCLUDE_DIR` and `mpg123_LIBRARIES` to the local x64 SDK paths. The overlay replaces five source files in the disposable checkout. Never publish this overlay or test binary.

## Stage and measure

Use a separate, locally prepared Beta III folder as `$stage`. Include the v0.2.0 gamefiles, raw `beta-assets/manifest.json`, installed assets, `OpenAL32.dll`, `libmpg123-0.dll` and the compiled Release `re3.exe`. Use native D3D9 or the same reviewed x64 DXVK `d3d9.dll` as the candidate. Keep the original Beta defaults. Use an isolated, writable data-only copy of classic GTA III as `$data`, with a short absolute ASCII path and no game executable. In `$stage\re3betamod.ini`, use only `[Game]` and `DataPath=<absolute path to the copy>`. Copy the supplied re3 defaults to `$data\re3.ini`. Set Width and Height to the matching 16:9 size, Windowed and NoMovies to 1, and both volumes to 0.

With pywin32, psutil and Microsoft Defender active, choose a fresh `$referenceReport` filename.

```powershell
$sha = (Get-FileHash "$build\src\Release\re3.exe" -Algorithm SHA256).Hash
python -B -m mods.open_beta.verify_fulger benchmark --root $stage --game $data --player-sha256 $sha --runs 10 --report $referenceReport
```

Each launch uses an unswitched desktop, a hidden nonactivating window and silent OpenAL. The shared probe sends Down through the menu handler. Windows performance-counter timing begins immediately before process creation and ends after the first presentation that reflects a changed selection on the same page. The first launch remains in the report. The median of the next ten supplies `fulger_ns`.

This measures a source-built, instrumented menu. It excludes installation, movies, physical input latency, display scanout and loading gameplay. The reference exits after the response. The candidate must additionally pass gameplay verification. The local comparison omitted six unavailable optional audio replacements and two movie replacements. Review the report’s `omitted` list, hashes, renderer and resolution before comparing. Keep missing media out of the stage unless supplied locally.
