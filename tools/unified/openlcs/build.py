"""Build the native reLCS Legacy adapter for converted Liberty City Stories data."""
import argparse
import importlib.util
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("vc_player", HERE.parent / "vc/build.py")
vc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(vc)
REVISION = '92a0ee371364bb42cecd0648c71a489a38de2092'
ARCHIVES = {
    'lcs.zip': '05197a76d8adf6bbd9062342ba10d419ebf1019d85161a21c4365e0811543154',
    **{k: v for k, v in vc.ARCHIVES.items() if k.endswith(".zst")},
}


def between(path, first, last, substitute):
    text = path.read_text(encoding="latin1")
    if substitute in text:
        return
    i = text.index(first)
    j = text.index(last, i + len(first))
    path.write_text(text[:i] + substitute + text[j:], encoding="latin1")


def windows(source):
    renderer = source / "vendor/librw/src/vulkan"
    vc.replace(renderer / "vkastc.cpp", [
        ('#include <sys/resource.h>\n#include <sys/syscall.h>', '#define NOMINMAX\n#include <windows.h>'),
        ('setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 15);',
         'SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);'),
    ])
    vc.replace(renderer / "vkshader.cpp", [
        ('#include <sys/stat.h>', '#include <sys/stat.h>\n#include <direct.h>'),
        ('mkdir(d, 0755);', '_mkdir(d);'),
    ])
    between(renderer / "vkvma.cpp", "static void*\nrwvk_aligned_alloc", "#define VMA_IMPLEMENTATION",
            '#include <malloc.h>\n#define VMA_SYSTEM_ALIGNED_MALLOC(size, alignment) _aligned_malloc(size, alignment)\n#define VMA_SYSTEM_ALIGNED_FREE(ptr) _aligned_free(ptr)\n')
    sdl = source / "src/skel/sdl2/sdl2.cpp"
    vc.replace(sdl, [
        ('long _dwOperatingSystemVersion;\n#include <sys/sysinfo.h>',
         '#define SDL_MAIN_HANDLED\n#define WITHWINDOWS\n#include <windows.h>\n'
         '#define LANG_OTHER LANG_NEUTRAL\n#define SUBLANG_OTHER SUBLANG_NEUTRAL\n'
         'DWORD _dwOperatingSystemVersion;\n#include <chrono>'),
    ])
    between(sdl, 'void _psCreateFolder(const char *path)', 'const char *_psGetUserFilesFolder()',
            '// The host creates the user directory before running the player.\n')
    between(sdl, '#ifndef __APPLE__\n  \tstruct sysinfo systemInfo;', '\n\tTheText.Unload();',
            '    MEMORYSTATUSEX stats = {};\n    stats.dwLength = sizeof(stats);\n'
            '    if (GlobalMemoryStatusEx(&stats)) _dwMemAvailPhys = stats.ullAvailPhys;\n')
    between(sdl, 'void terminateHandler(', 'void resizeCB(', '// Win32 events are handled by SDL.\n')
    between(sdl, 'double\npsTimer(void)', '\n}',
            'RwUInt32\npsTimer(void)\n{\n    return SDL_GetTicks();')
    between(sdl, '\tstruct sigaction act;', '\t/*\n\t * Initialize the platform independent data.',
            '\tSDL_SetMainReady();\n')
    vc.player_sources(source, "reLCS", REVISION)
    vc.replace(source / "src/CMakeLists.txt", [
        ('target_link_options(reLCS PRIVATE -static)', 'target_link_options(reLCS PRIVATE -static)\n'
         'set_source_files_properties("' + (vc.ROOT / 'src/unified/vc/VcPlayer.cpp').as_posix() +
         '" PROPERTIES COMPILE_DEFINITIONS RNC_PLAYER_GAME=4)'),
    ])


def build(args):
    workspace = args.work.resolve()
    if args.inputs:
        vc.prepare(workspace, args.inputs.resolve(), ARCHIVES, REVISION)
    marker = workspace / ".vc-scratch"
    if not marker.is_file() or marker.read_text(encoding="ascii") != REVISION:
        raise RuntimeError("Use --inputs to create a fresh adapter build first")
    source = workspace / f"reLCS-Legacy-{REVISION}"
    windows(source)
    vc.compile_player(args, source, source / "vendor/librw", "reLCS", "openlcs")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inputs", type=Path, help="directory with the three pinned archives for a fresh build")
    parser.add_argument("--work", type=Path, default=vc.ROOT / "build/unified-openlcs")
    parser.add_argument("--shaders", type=Path, help="existing clang64 directory for local development")
    for name in ("llvm", "sdl", "vulkan"):
        parser.add_argument("--" + name, type=Path, required=True)
    build(parser.parse_args())
