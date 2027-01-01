# Native Vice City adapter for Windows x64

This opt-in local build connects the unified host to the SDL2 and Vulkan path of
[Polarrrris/reVC-Vulkan](https://github.com/Polarrrris/reVC-Vulkan/tree/c9d7ec6ea7a573582f4c0647b8641d73ad845445).
It uses that project's fixed 30 Hz game simulation and interpolated display.
Use an existing, licensed classic PC Vice City installation. No game executable,
data, shaders or third-party source tree is included in this adapter.

## Local build

Use Python 3, CMake, Ninja, tar with Zstandard support, LLVM-MinGW x64 UCRT,
the [SDL2 MinGW development package](https://github.com/libsdl-org/SDL/releases/tag/release-2.32.10)
and an x64 Vulkan import library for vulkan-1.dll. The build used LLVM-MinGW
20261215 and SDL 2.32.10. Put cmake, ninja and tar on PATH.

Save these four unmodified archives in a separate input directory.

- [reVC source](https://codeload.github.com/Polarrrris/reVC-Vulkan/zip/c9d7ec6ea7a573582f4c0647b8641d73ad845445) as `vc.zip`
- [librw-vulkan source](https://codeload.github.com/Polarrrris/librw-vulkan/zip/0cc4af5669523418999f9d46f13a497468c9f3fd) as `rw.zip`
- [MSYS2 clang64 glslang](https://repo.msys2.org/mingw/clang64/mingw-w64-clang-x86_64-glslang-16.7.0-1-any.pkg.tar.zst) with its original filename
- [MSYS2 clang64 SPIRV-Tools](https://repo.msys2.org/mingw/clang64/mingw-w64-clang-x86_64-spirv-tools-3~1.4.370.0-1-any.pkg.tar.zst) with its original filename

From the repository root, set these arguments to the local dependency paths.

```powershell
python tools/unified/vc/build.py --inputs C:\deps\vc-inputs --llvm C:\deps\llvm-mingw --sdl C:\deps\SDL2-2.32.10\x86_64-w64-mingw32 --vulkan C:\deps\libvulkan.a
```

The first build verifies SHA-256 digests and creates a fresh
`build/unified-vc` workspace. Only extracted build files are patched. Omit
`--inputs` when repeating the command in the same workspace. Select another
new directory with `--work` to build independently.

Place the entire generated `engines/vc` folder under the host's directory.
Its local runtime includes the adapter, SDL2, OpenAL, mpg123 and reVC's
supplementary files. The host supplies the original data folder and
`userfiles/vc` for saves, settings and generated caches. Keep this user folder
separate and short. The upstream save routines need paths representable on
the Windows code page, with at most 210 bytes for the user directory.
Existing user files take priority over the module's supplementary files and
the original data when resolving relative asset names. The original installation
is not a DLL search path. No custom music or skin migration is performed.

## Upstream notices

The [reVC project notice](https://github.com/Polarrrris/reVC-Vulkan/blob/c9d7ec6ea7a573582f4c0647b8641d73ad845445/README.md#origin-and-credits)
credits aap, erorcun, Fire_Head, Nick007J, Serge, shfil and other contributors,
with the SDL2 source from nosro1 and Vulkan work from Polarrrris. The reVC authors
do not grant a general license. They request open derivatives with attribution
for education, documentation and modding. Keep these builds local.
[librw](https://github.com/Polarrrris/librw-vulkan/blob/0cc4af5669523418999f9d46f13a497468c9f3fd/LICENSE)
is copyright 2014 aap, MIT. Both notices are copied into the local module
directory. Each tool and runtime dependency retains its own terms.
