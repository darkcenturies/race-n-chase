# Liberty City Stories with converted PC data

This optional player loads an existing converted Liberty City Stories folder,
including the OpenLCS layout with `data/gta_lcs.dat`, `data/main.scm` and
`models/gta3.img`. The host loads our own local x64 player and reads original
assets from the selected directory. It does not launch OpenLCS.exe or use
the installed game's DLLs. The separate disc player handles extracted PS2 data.

## Building locally

Use the [Vice City toolchain](../vc/README.md), including the same two
MSYS2 clang64 archives and only the following source archive in the input folder.

- [Polarrrris/reLCS-Legacy at 92a0ee37](https://codeload.github.com/Polarrrris/reLCS-Legacy/zip/92a0ee371364bb42cecd0648c71a489a38de2092) as `lcs.zip`

```powershell
python tools/unified/openlcs/build.py --inputs C:\deps\lcs-inputs --llvm C:\deps\llvm-mingw --sdl C:\deps\SDL2-2.32.10\x86_64-w64-mingw32 --vulkan C:\deps\libvulkan.a
```

The first build verifies all three hashes and creates a fresh
`build/unified-openlcs` tree. Omit `--inputs` to rebuild from that tree.
Stage its complete `engines/openlcs` folder next to the unified host.
Use `--game lcs --data "C:\Games\OpenLCS"` with your own data path.
Settings, generated files and saves go in `userfiles/openlcs`. The adapter
does not transfer saves, load the installed reLCS.ini or assume compatibility
between save formats. The same Windows save path limits apply as in Vice City.

The player shares the Vice City directory adapter and host frame callbacks.
It uses the Legacy project's own librw Vulkan fork and game timing. The build
adapts the Linux SDL2 entry point, timer, memory queries and Vulkan allocation
to Windows. Variants of converted data may have different model or mission IDs.

## Credits and terms

See [the upstream notice](https://github.com/Polarrrris/reLCS-Legacy/blob/92a0ee371364bb42cecd0648c71a489a38de2092/README.md#credits)
for the re3 team, reStories, stingziz0u's reLCS-PS3, Nosro's SDL2 work,
Polarrrris and the other contributors. The authors do not grant a general
license and request open, attributed changes for educational, documentation
and modding purposes. Keep builds local. The supplied librw license is MIT,
copyright 2014 aap. Both notices are copied alongside the local player.
