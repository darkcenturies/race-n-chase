# Stories players for Windows x64

The unified build makes two small player DLLs. Each runs the corresponding
native Windows executable and waits for its exit code. This keeps the original
process image layout required by the ports' 32-bit address references, as
documented in [reLCS](https://github.com/Polarrrris/reLCS/blob/v1.0-test4/cmake/Game.cmake)
and [reVCS](https://github.com/Polarrrris/reVCS/blob/v1.0/cmake/Game.cmake).
When a plugin is active, the host supplies a private counting semaphore to
the Vulkan layer in the child. Each successful or suboptimal present signals
the host to call the plugin on its own thread. The plugin stays in the host
and has no direct access to the child simulation. Without plugins the bridge
simply waits for the child to exit.

## Local setup

Obtain the Windows x86_64 archives from [reLCS v1.0-test4](https://github.com/Polarrrris/reLCS/releases/tag/v1.0-test4)
and [reVCS v1.0](https://github.com/Polarrrris/reVCS/releases/tag/v1.0). Leave
their filenames unchanged. From the project root, replace the first folder
with the archive location and the second with the directory containing reGTA.exe.

```powershell
python tools/unified/stories/stage.py "D:\Downloads" "build\unified\unified\Release"
```

Append `--game reLCS` or `--game reVCS` for one title. The script verifies
the SHA-256 digest and stages the game executable and license texts. No
automatic downloads or game files are included. Keep this local.

Use your own US PS2 disc files. If necessary, run the upstream package's
importer separately and select its extracted `data` folder. This is the
directory containing `SYSTEM.CNF` and `AUDIO/MUSIC`.

| Game | US boot file | Script | Upstream runtime |
| --- | --- | --- | --- |
| Liberty City Stories | SLUS_214.23 | DATA/MAIN.SCM | engines/lcs/reLCS.exe |
| Vice City Stories | SLUS_215.90 | MAIN.SCM | engines/vcs/reVCS.exe |

The host uses separate save, settings and shader cache directories for each
title. It supplies the same environment variables as the upstream Windows
launchers for [LCS](https://github.com/Polarrrris/reLCS/blob/v1.0-test4/package/windows/play.cpp)
and [VCS](https://github.com/Polarrrris/reVCS/blob/v1.0/package/windows/play.cpp).
The data check only identifies the layout. CTest uses a synthetic child
process to check path handling, queued frame delivery, position sampling
and exit codes. Neither check proves gameplay.

When a plugin requests world updates the bridge reads the child's diagnostic
output through an inherited pipe. Only the latest player position and game
clock are exposed. These samples can lag presentation. Vehicle, velocity
and mission fields are unavailable. The converted OpenLCS player runs in
process and takes its measurements directly after physics instead.
