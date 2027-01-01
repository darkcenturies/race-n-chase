"""Build the opt-in x64 Vice City adapter against local, pinned source inputs."""
import argparse
import hashlib
from pathlib import Path
import os
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[3]
VC = 'c9d7ec6ea7a573582f4c0647b8641d73ad845445'
RW = '0cc4af5669523418999f9d46f13a497468c9f3fd'
ARCHIVES = {
    'vc.zip': '065494b9a227eeb8d8270a1ea3492107d1ea9dfa7fe6abf985e8cc0f11886586',
    'rw.zip': '3b11aa50111ad3bb4a93f2eddd71b0f4e2df55a4fca451db5218254779800f0d',
    'mingw-w64-clang-x86_64-glslang-16.7.0-1-any.pkg.tar.zst':
        'b4af5d5708ba219f52a310e58f438861ed2cac0d989a83abc1e81c509e0a32c1',
    'mingw-w64-clang-x86_64-spirv-tools-3~1.4.370.0-1-any.pkg.tar.zst':
        '0d2001fb1f5563fbd1b1c0282527f6f1c2b6046e379e9df15009914bd28e641b',
}


def prepare(workspace, inputs, archives=ARCHIVES, revision=VC+RW):
    """Unpack only pinned archives into a new disposable build directory."""
    for name, digest in archives.items():
        if hashlib.sha256((inputs / name).read_bytes()).hexdigest() != digest:
            raise RuntimeError(f"Unexpected archive {name}")
    workspace.mkdir(parents=True, exist_ok=False)
    for name in archives:
        members = [] if name.endswith('.zip') else ['clang64/include', 'clang64/lib']
        subprocess.run(["tar", "-xf", inputs / name, "-C", workspace, *members], check=True)
    (workspace / ".vc-scratch").write_text(revision, encoding="ascii")


def replace(path, changes):
    original = text = path.read_text(encoding="latin1")
    for old, new in changes:
        if new in text:
            continue
        if text.count(old) != (2 if old == "m_pFile = fopen(path," else 1):
            raise RuntimeError(f"Unexpected source in {path} at {old}")
        text = text.replace(old, new)
    if text != original:
        path.write_text(text, encoding="latin1")


def build(args):
    workspace = args.work.resolve()
    if args.inputs:
        prepare(workspace, args.inputs.resolve())
    marker = workspace / ".vc-scratch"
    if not marker.is_file() or marker.read_text(encoding="ascii") != VC + RW:
        raise RuntimeError("Use --inputs to create a fresh adapter build first")
    source = workspace / f"reVC-Vulkan-{VC}"
    rw = workspace / f"librw-vulkan-{RW}"
    player_sources(source, "reVC", VC)
    compile_player(args, source, rw, "reVC", "vc")


def player_sources(source, target, revision):
    adapter = ROOT / "src/unified/vc/VcPlayer.cpp"
    # Sample the simulation after physics, independently of display rate.
    core = source / "src/core"
    shutil.copyfile(ROOT / "src/unified/WorldStep.inc", core / "RncWorldStep.inc")
    replace(core / "Game.cpp", [
        ('#include "Script.h"', '#include "Script.h"\n#include "PlayerInfo.h"\n#include "Vehicle.h"'),
        ("CWorld::Process();", 'CWorld::Process();\n#include "RncWorldStep.inc"'),
    ])
    # Use the player's existing damping coefficient and reference timestep.
    # Preserve the original single-tick operation exactly at nominal speed.
    replace(source / "src/vehicles/Door.cpp", [
        ('#include "Door.h"', '#include "Door.h"\n#include "Timer.h"\n#include <cmath>'),
        ('m_fAngVel *= 0.945f;', 'const float steps = CTimer::GetTimeStepFix();\n'
         '\tm_fAngVel *= steps == 1.0f ? 0.945f : std::pow(0.945f, steps);'),
        ('m_fAngle += m_fAngVel;', 'm_fAngle += m_fAngVel * steps;'),
    ])
    utf8 = 'extern "C" const char* RncVcUtf8Path(const char*);'
    replace(source / "CMakeLists.txt", [
        ('get_git_head_revision(GIT_REFSPEC GIT_SHA1 "ALLOW_LOOKING_ABOVE_CMAKE_SOURCE_DIR")',
         f'set(GIT_SHA1 "{revision}")'),
    ])
    replace(source / "src/CMakeLists.txt", [
        ('add_executable(${EXECUTABLE} WIN32', 'add_library(${EXECUTABLE} SHARED\n    "' + adapter.as_posix() + '"'),
        ('CXX_STANDARD 11', 'CXX_STANDARD 17'),
        (target + '_platform_target(${EXECUTABLE} INSTALL)',
         f'set_target_properties({target} PROPERTIES OUTPUT_NAME "player" PREFIX "")\ntarget_link_options({target} PRIVATE -static)'),
    ])
    replace(source / "src/skel/sdl2/sdl2.cpp", [
        ('const char* SDL_GAMEPAD_DB_PATH = "gamecontrollerdb.txt";',
         'const char* SDL_GAMEPAD_DB_PATH = RncVcUtf8Path("gamecontrollerdb.txt");'),
        ('#include <chrono>', '#include <chrono>\n' + utf8),
        ('main(int argc, char *argv[])', 'RncVcMain(int argc, char *argv[])'),
        ('const char *_psGetUserFilesFolder()\n{\n\tstatic char szUserFiles[256];\n\tstrcpy(szUserFiles, "userfiles");\n\t_psCreateFolder(szUserFiles);\n\treturn szUserFiles;',
         'extern "C" const char* RncVcUser();\nconst char *_psGetUserFilesFolder()\n{\n\treturn RncVcUser();'),
        ('void\npsCameraShowRaster(RwCamera *camera)\n{', 'extern "C" void RncVcFrame();\nvoid\npsCameraShowRaster(RwCamera *camera)\n{\n\tRncVcFrame();'),
    ])
    opened = 'extern "C" FILE* RncVcOpen(const char*, const char*);'
    replace(source / "src/peds/CivilianPed.cpp", [
        ('#include "common.h"', '#include <cfloat>\n#include "common.h"'),
    ])
    replace(source / "src/skel/crossplatform.h", [
        ('#define fcaseopen fopen', opened + '\n#define fcaseopen RncVcOpen'),
    ])
    replace(source / "src/core/CdStream.cpp", [
        ('struct CdReadInfo\n{', 'extern "C" const wchar_t* RncVcReadPath(const char*);\nstruct CdReadInfo\n{'),
        ('= CreateFile(path,', '= CreateFileW(RncVcReadPath(path),'),
    ])
    replace(source / "src/audio/oal/stream.cpp", [
        ('#include "common.h"', '#include "common.h"\n' + opened),
        ('#include <mpg123.h>', '#include <mpg123.h>\n' + utf8),
        ('mpg123_open(m_pMH, m_pPath)', 'mpg123_open(m_pMH, RncVcUtf8Path(m_pPath))'),
        ('m_pFile = fopen(path,', 'm_pFile = RncVcOpen(path,'),
        ('FILE *f = fopen(m_pPath,', 'FILE *f = RncVcOpen(m_pPath,'),
    ])
    replace(source / "src/fakerw/fake.cpp", [
        ('static rw::MemoryFunctions gMemfuncs;', opened + '\nstatic rw::MemoryFunctions gMemfuncs;'),
        ('return Engine::open(&openParams);', 'if (!Engine::open(&openParams)) return false;\n\trw::engine->filefuncs.rwfopen = [](const char* path, const char* mode) -> void* { return RncVcOpen(path, mode); };\n\treturn true;'),
    ])
def compile_player(args, source, rw, target, code):
    workspace = args.work.resolve()
    llvm = args.llvm.resolve() / "bin"
    os.environ["PATH"] = str(llvm) + os.pathsep + os.environ["PATH"]
    sdl = args.sdl.resolve()
    shaders = getattr(args, "shaders", None) or workspace / "clang64"
    shaders = shaders.resolve()
    config = {
        "CMAKE_C_COMPILER": llvm / "clang.exe",
        "CMAKE_CXX_COMPILER": llvm / "clang++.exe",
        "CMAKE_RC_COMPILER": llvm / "windres.exe",
        "CMAKE_BUILD_TYPE": "Release",
        "CMAKE_POLICY_VERSION_MINIMUM": "3.5",
        "CMAKE_C_FLAGS": "-fno-strict-aliasing -fwrapv",
        "CMAKE_CXX_FLAGS": "-fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks",
        "LIBRW_PLATFORM": "GL3", "LIBRW_GL3_GFXLIB": "SDL2", "LIBRW_GL3_VULKAN": "ON",
        "LIBRW_TOOLS": "OFF", "LIBRW_INSTALL": "OFF", target.upper()+"_INSTALL": "OFF",
        "SDL2_INCLUDE_DIR": sdl / "include/SDL2", "SDL2_LIBRARY": sdl / "lib/libSDL2.dll.a",
        "VULKAN_LIBRARY": args.vulkan.resolve(), "GLSLANG_INCLUDE_DIR": shaders / "include",
        "OPENAL_INCLUDE_DIR": source / "vendor/openal-soft/include",
        "OPENAL_LIBRARY": source / "vendor/openal-soft/libs/Win64/libOpenAL32.dll.a",
        "mpg123_INCLUDE_DIR": source / "vendor/mpg123/include",
        "mpg123_LIBRARIES": source / "vendor/mpg123/lib/Win64/libmpg123-0.lib",
    }
    if target == "reVC":
        config.update(REVC_LIBRW_SOURCE_DIR=rw, REVC_FIXED30="ON", REVC_PS2IMPORT="OFF")
    for lib in ("glslang-default-resource-limits", "glslang", "SPIRV", "SPIRV-Tools-opt", "SPIRV-Tools"):
        config["LIB_" + lib.replace("-", "_")] = shaders / f"lib/lib{lib}.a"
    out = workspace / "build"
    flags = [f"-D{k}={v.as_posix() if isinstance(v, Path) else v}" for k, v in config.items()]
    subprocess.run(["cmake", "-G", "Ninja", "-S", source, "-B", out, *flags], check=True)
    subprocess.run(["cmake", "--build", out, "--parallel", "3", "--target", target], check=True)
    dest = workspace / "engines" / code
    dest.mkdir(parents=True, exist_ok=True)
    for dll in (out / "src/player.dll", source / "vendor/openal-soft/dist/Win64/OpenAL32.dll",
                source / "vendor/mpg123/dist/Win64/libmpg123-0.dll", sdl / "bin/SDL2.dll"):
        shutil.copy2(dll, dest)
    shutil.copytree(source / "gamefiles", dest / "gamefiles", dirs_exist_ok=True)
    shutil.copy2(source / "README.md", dest / f"{target}-notice.md")
    shutil.copy2(rw / "LICENSE", dest / "librw-license.txt")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inputs", type=Path, help="directory containing the four original archives for a fresh build")
    parser.add_argument("--work", type=Path, default=ROOT / "build/unified-vc")
    for name in ("llvm", "sdl", "vulkan"):
        parser.add_argument("--" + name, type=Path, required=True)
    build(parser.parse_args())
