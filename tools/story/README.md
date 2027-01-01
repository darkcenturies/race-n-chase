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

## Shared engine checks

The Release link compiles the four common implementation files once with
MSVC. It binds the original simulation services through a C-compatible
table, uses native compiler flags for each chapter and rejects missing
references or duplicate definitions for the 18 common operations. The
classic box test remains separate from the sphere test used by all four.
Use a full link after changing bindings or any of their headers. A change
confined to a core implementation file can use the existing relink option.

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
dispatch, clock, motion, wheels and visibility tests. Confirm the binary
hash, window ownership, actual input and changed objective separately.
The counters group related calls. They do not measure frame rate, exact
per-function coverage or overall engine completion.
