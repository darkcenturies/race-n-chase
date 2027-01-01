"""Adapt only the CMake build tree. Refuse an unfamiliar source layout."""
import re
import sys
import zipfile
from pathlib import Path


engine, rw, archive, build = map(Path, sys.argv[1:])
src = engine / "src"
vk = rw / "src/vulkan"


def write(path, data):
    if not path.exists() or path.read_bytes() != data:
        path.write_bytes(data)


def edit(path, *pairs):
    # Some files contain legacy Windows characters. Preserve their bytes.
    if path.is_relative_to(rw):
        with zipfile.ZipFile(archive) as upstream:
            data = upstream.read(path.relative_to(rw.parent).as_posix())
    else:
        data = path.read_bytes()
    text = data.decode("latin1").replace("\r\n", "\n")
    for marker, replacement in pairs:
        if isinstance(marker, tuple):
            start = text.index(marker[0])
            end = text.index(marker[1], start) if marker[1] else len(text)
            text = text[:start] + replacement + text[end:]
        else:
            if marker not in text:
                raise ValueError(f"{path}: missing Vulkan adaptation point {marker!r}")
            text = text.replace(marker, replacement)
    write(path, text.encode("latin1"))


headers = (vk / "ext/include/vulkan/vulkan_core.h").read_bytes()
names = sorted(set(re.findall(rb"VKAPI_CALL\s+(vk\w+)\s*\(", headers)))
if b"vkCreateInstance" not in names:
    raise ValueError("Missing Vulkan loader declarations")
write(build / "vulkan.def", b"LIBRARY vulkan-1.dll\nEXPORTS\n" + b"\n".join(names) + b"\n")

# Consult the same read-only game folder resolver as the classic player.
# Retain librw's matching file open/close callbacks and keep writes local.
edit(rw / "src/base.cpp", ("namespace rw {", "extern const char* Re3GameDataPath(const char*, bool);\nnamespace rw {"),
     ("engine->filefuncs.rwfopen(path, mode);",
      "engine->filefuncs.rwfopen(::Re3GameDataPath(path, mode && mode[0] == 'r' && !strchr(mode, '+')), mode);"))

# The Win32 skeleton owns the only game window. Keep this true on mode changes.
edit(vk / "vkastc.cpp", ("#include <unistd.h>", "#include <io.h>"))
edit(vk / "vkshader.cpp", ("#include <sys/stat.h>", "#include <sys/stat.h>\n#include <direct.h>"),
     ("<glslang/SPIRV/GlslangToSpv.h>", "<SPIRV/GlslangToSpv.h>"))
edit(vk / "vkdevice.cpp",
     ("if(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK)){",
      "SDL_SetMainReady();\n\tif(SDL_Init(SDL_INIT_VIDEO)){"),
     (("if(mode->flags & VIDEOMODEEXCLUSIVE){", "if(w == nil){"),
      'SDL_SetHint(SDL_HINT_VIDEO_FOREIGN_WINDOW_VULKAN, "1");\n'
      '\tw = SDL_CreateWindowFrom(*win.pWindow);\n\t'),
     ("*win.pWindow = w;", ""))
edit(src / "fakerw/fake.cpp",
     ("openParams = *(EngineOpenParams*)initParams->displayID;", """static SDL_Window *native;
    native = reinterpret_cast<SDL_Window*>(initParams->displayID);
    openParams.window = &native;
    openParams.windowtitle = "Race'n'Chase";"""),
     ("rw::d3d::isP8supported = false;", ""))

# Use the new librw target, retaining DirectInput and Win32 controller paths.
edit(engine / "CMakeLists.txt", ("add_subdirectory(vendor/librw)", "set(LIBRW_PLATFORM GL3)"))
edit(src / "CMakeLists.txt",
     (("if(MSVC)\n target_compile_definitions(re3 PRIVATE GTA2K_NATIVE_D3D9_BACKEND)",
       "target_sources("),
      "target_compile_definitions(re3 PRIVATE SDL_MAIN_HANDLED)\n"
      "add_dependencies(re3 rnc_vulkan_runtime)\n\n"))
for part in ("core/ControllerConfig.h", "core/ControllerConfig.cpp", "skel/crossplatform.h",
             "core/Frontend.cpp"):
    edit(src / part, ("RW_D3D9", "_WIN32"), ("RW_GL3", "LIBRW_GLFW"))
edit(src / "core/Pad.cpp", ("RW_D3D9", "_WIN32"))
edit(src / "core/common.h", ("#undef WITHDINPUT", ""))
edit(src / "core/main.cpp", ('"OpenGL "', '"Vulkan "'))
edit(src / "skel/win/win.cpp",
     (('#ifndef USE_D3D9\n#pragma comment( lib, "d3d8.lib" )', '#pragma comment( lib, "ddraw.lib" )'), ""),
     (("DWORD GetDXVersion()\n{", "#ifndef _WIN64"), ""),
     ("StartupVideoMemory(&", "_GetVideoMemInfo(&"),
     ("    BeginStartupGraphics();", ""), ("        EndStartupGraphics();", ""),
     ("defined RW_D3D9 || defined RWLIBS", "defined _WIN32 || defined RWLIBS"),
     (("UINT GetBestRefreshRate(UINT width, UINT height, UINT depth)", "\n/*"),
      "UINT GetBestRefreshRate(UINT, UINT, UINT) { return UINT(-1); }\n"))

# Disable platform-specific effects without disabling the standard raster path.
edit(src / "core/config.h", ("#define SCREEN_DROPLETS", "#undef SCREEN_DROPLETS"),
     ("#define NEW_RENDERER", "#undef NEW_RENDERER"),
     ("#define EXTENDED_PIPELINES", "#undef EXTENDED_PIPELINES"),
     ("!defined(RW_GL3) && defined(_WIN32)", "defined(_WIN32)"))
edit(src / "renderer/Renderer.cpp",
     (("static void SetBetaCarLight(CVehicle *vehicle)", "\nvoid\nCRenderer::RenderOneNonRoad"),
      "static void SetBetaCarLight(CVehicle *) {}\n"),
     ("rw::d3d::setCarLightPlane(nil, nil);", ""))
edit(src / "extras/PauseBackdrop.cpp",
     (("using Microsoft::WRL::ComPtr;", None), """signed char blur = 0;
bool NeedsScene() { return false; }
void Capture() {}
bool Visible() { return false; }
bool Draw() { return false; }
void Release() {}
}
"""))
edit(src / "extras/PreviewDepth.cpp",
     (('#include "../../vendor/librw/src/d3d/rwd3dimpl.h"', None),
      "void CollectionRenderPlayerPreview(RpClump *model) { Re3PreviewRender(model); }\n"))
edit(src / "core/CollectionModMenu.cpp",
     ("#if defined(RW_D3D9)\nstruct ParticleTextureChange",
      "bool ReloadParticleDictionary(const std::filesystem::path&) { return false; }\n"
      "#if defined(RW_D3D9)\nstruct ParticleTextureChange"),
     ("#if defined(RW_D3D9) && (defined(COLLECTION_MENU_VICE)",
      "static bool CollectionBetaAoSupported() { return false; }\n"
      "#if defined(RW_D3D9) && (defined(COLLECTION_MENU_VICE)"))
edit(src / "extras/postfx.cpp",
     ("#if defined(RW_D3D9) || defined(RW_D3D11)",
      "#if defined(RW_D3D9) || defined(RW_D3D11) || defined(RW_VULKAN)"))
edit(src / "extras/trail.cpp", (" | rw::Raster::C16161616", ""),
     ("(pBuffers[0]->raster->format & 0xF00) == rw::Raster::C16161616", "false"))
edit(src / "extras/PixelHost.cpp",
     ("int Re3PixelWorldModel(){return -1;}", """#include "WaterLevel.h"
bool Re3PixelStormEnabled() { return false; }
bool Re3PixelRain() { return false; }
bool Re3PixelFog() { return false; }
bool BetaApplyVisual(const char*, bool) { return false; }
bool Re3WaterBuoyancyLevel(float x, float y, float z, float* level, bool touching) {
    return CWaterLevel::GetWaterLevel(x, y, z, level, touching);
}
int Re3PixelWorldModel(){return -1;}"""))
