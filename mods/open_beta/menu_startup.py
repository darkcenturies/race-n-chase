"""Prepare immutable D3D9 adapter data during standalone profile setup."""

from pathlib import Path


def edit(path: Path, *changes):
    source = path.read_text(encoding="latin1")
    for old, new in changes:
        if source.count(old) != 1:
            raise ValueError(f"{path.name}: startup marker changed: {old}")
        source = source.replace(old, new)
    path.write_bytes(source.encode("latin1"))


# Only the adapter interface crosses threads. Device and RW lifetime, memory
# allocation, and all window operations stay with the foreground owner.
PROBE = r"""
struct StartupAdapter {
    IDirect3D9 *api = nullptr;
    UINT count = 0, index = 0;
    D3DCAPS9 caps{};
    D3DDISPLAYMODE desktop{};
    std::vector<D3DDISPLAYMODE> modes;
    ~StartupAdapter() { if (api) api->Release(); }
};
static std::future<std::unique_ptr<StartupAdapter>> startup;

void beginAdapterProbe() {
    startup = std::async(std::launch::async, [] {
        auto result = std::make_unique<StartupAdapter>();
        auto &a = *result;
        a.api = Direct3DCreate9(D3D_SDK_VERSION);
        if (!a.api) return std::unique_ptr<StartupAdapter>();
        a.count = a.api->GetAdapterCount();
        for (; a.index < a.count; ++a.index)
            if (a.api->GetDeviceCaps(a.index, D3DDEVTYPE_HAL, &a.caps) == D3D_OK) break;
        if (a.index == a.count || FAILED(a.api->GetAdapterDisplayMode(a.index, &a.desktop)))
            return std::unique_ptr<StartupAdapter>();
        for (auto format : fbFormats) {
            UINT count = a.api->GetAdapterModeCount(a.index, format);
            for (UINT j = 0; j < count; ++j) {
                D3DDISPLAYMODE mode{};
                if (FAILED(a.api->EnumAdapterModes(a.index, format, j, &mode)))
                    return std::unique_ptr<StartupAdapter>();
                a.modes.push_back(mode);
            }
        }
        return result;
    });
}

void cancelAdapterProbe() {
    if (startup.valid()) startup = {};
}

static bool useStartupAdapter() {
    if (!startup.valid()) return false;
    std::unique_ptr<StartupAdapter> a;
    try { a = startup.get(); } catch (...) { return false; }
    if (!a) return false;
    d3d9Globals.d3d9 = a->api;
    a->api = nullptr;
    d3d9Globals.numAdapters = a->count;
    d3d9Globals.adapter = a->index;
    d3d9Globals.caps = a->caps;
    rwFree(d3d9Globals.modes);
    d3d9Globals.modes = rwNewT(DisplayMode, a->modes.size() + 1, ID_DRIVER | MEMDUR_EVENT);
    d3d9Globals.modes[0].mode = a->desktop;
    d3d9Globals.modes[0].flags = 0;
    d3d9Globals.numModes = 1;
    for (auto &mode : a->modes) addVideoMode(&mode);
    return true;
}

"""

BACKEND = r"""
namespace rw { namespace d3d { void beginAdapterProbe(); void cancelAdapterProbe(); } }
void _GetVideoMemInfo(LPDWORD, LPDWORD);
static std::future<std::pair<DWORD, DWORD>> memoryProbe;

void BeginStartupGraphics() {
    try {
        PrepareBackend({}, true);
        if (!graphicsLibrary) return;
        rw::d3d::beginAdapterProbe();
        memoryProbe = std::async(std::launch::async, [] {
            DWORD total = 0, available = 0;
            _GetVideoMemInfo(&total, &available);
            return std::make_pair(total, available);
        });
    } catch (...) {
        // Normal startup retries synchronously and reports any backend error.
    }
}

void EndStartupGraphics() {
    rw::d3d::cancelAdapterProbe();
    if (memoryProbe.valid()) memoryProbe = {};
}

void StartupVideoMemory(DWORD *total, DWORD *available) {
    if (memoryProbe.valid()) {
        try {
            auto result = memoryProbe.get();
            if (result.first) {
                *total = result.first;
                *available = result.second;
                return;
            }
        } catch (...) {}
    }
    _GetVideoMemInfo(total, available);
}

void Gta2kPrepareGraphicsBackend(const std::filesystem::path& root) {
    PrepareBackend(root, false);
}
"""


# Transparent 8-bit PC dictionaries otherwise expand all indices into
# a temporary RGBA image, scan it for alpha, then swizzle every pixel
# through a function pointer. Select the same destination format using
# only referenced palette entries and swizzle the 256 colors once.
INDEXED = r"""
        if (pallen == 256 && numLevels == 1 && (format & 7) == Raster::TEXTURE &&
            !(format & (Raster::MIPMAP | Raster::AUTOMIPMAP)) &&
            width > 0 && height > 0 && uint32(width) * uint32(height) == size) {
            bool alpha = false;
            for (uint32 k = 0; k < size; k++)
                if (palette[4 * data[k] + 3] != 255) { alpha = true; break; }
            if (alpha) {
                uint8 bgra[256][4];
                for (int k = 0; k < 256; k++)
                    conv_BGRA8888_from_RGBA8888(bgra[k], palette + k * 4);
                ras = Raster::create(width, height, 32, Raster::TEXTURE | Raster::C8888);
                if (ras && ras->lock(0, Raster::LOCKWRITE | Raster::LOCKNOFETCH)) {
                    const uint8 *index = data;
                    for (int y = 0; y < height; y++) {
                        uint8 *row = ras->pixels + y * ras->stride;
                        for (int x = 0; x < width; x++, index++)
                            memcpy(row + 4 * x, bgra[*index], 4);
                    }
                    ras->unlock(0);
                    rwFree(data);
                    img->destroy();
                    return ras;
                }
                if (ras) ras->destroy();
                ras = nil;
            }
        }
"""


def patch(src: Path):
    # Resolve the startup page before its first input pass. Retain the
    # original draw fallback and any profile-specific page initialization.
    frontend = src / "core/Frontend.cpp"
    code = frontend.read_text(encoding="latin1")
    start = "#else\n\tif (m_nCurrScreen == MENUPAGE_NONE) {\n\t\tif (m_bGameNotLoaded) {\n"
    if code.count(start) != 1:
        raise ValueError("Unexpected frontend startup selection")
    body = code.split(start, 1)[1].split("\n\t\t} else {", 1)[0]
    textures = "\t\tLoadAllTextures();"
    edit(frontend, (textures, textures + """
#ifndef PS2_LIKE_MENU
        if (m_bGameNotLoaded && m_nCurrScreen == MENUPAGE_NONE) {
""" + body + """
        }
#endif"""))
    device = src.parent / "vendor/librw/src/d3d/d3ddevice.cpp"
    indices = "stream->read8(data, size);\n\n\t\tif(ras){"
    edit(device.with_name("d3d8.cpp"), (indices, "stream->read8(data, size);" + INDEXED + "\n\t\tif(ras){"))
    marker = "static void\nmakeVideoModeList(void)"
    factory = "d3d9Globals.d3d9 = Direct3DCreate9(D3D_SDK_VERSION);"
    edit(device,
         ("#include <stdio.h>", "#include <future>\n#include <vector>\n#include <stdio.h>"),
         (marker, PROBE + marker),
         (factory, "if (useStartupAdapter()) return 1;\n\t" + factory))
    # Resolve the same absolute library path on both paths. Never consult a
    # mod directory for a graphics DLL. Verification uses a disposable cache.
    edit(src / "extras/GraphicsBackend.cpp",
         ("#include <delayimp.h>", "#include <delayimp.h>\n#include <future>"),
         ("void Gta2kPrepareGraphicsBackend(const std::filesystem::path& root){",
          "static void PrepareBackend(const std::filesystem::path& root, bool early){"),
         ("const auto files=count &&", """if(early && vulkan && !testVulkan)return;
    const auto files=early ? std::filesystem::path(executable).parent_path()/L".test" : count &&"""),
         ("std::filesystem::create_directories(files);",
          "if(!early || testVulkan)std::filesystem::create_directories(files);"),
         ("graphicsLibrary=LoadLibraryExW", "if(!graphicsLibrary) graphicsLibrary=LoadLibraryExW"),
         ("// Keep the module", "if(early)return;\n    // Keep the module"),
         ("}\n#endif", "}\n" + BACKEND + "#endif"))
    win = src / "skel/win/win.cpp"
    code = win.read_bytes().decode("latin1")
    names = code[code.index("/* Get the names of all the sub systems */"):
                 code.index("/* Get the default selection */")]
    frontend = code.index("case GS_INIT_FRONTEND:")
    duplicate = code[frontend:code.index("FrontEndMenuManager.m_bGameNotLoaded = true;", frontend)]
    once = code.index("case GS_INIT_ONCE:")
    splash = code[code.index("#ifdef FIX_BUGS", once):code.index("if ( !CGame::InitialiseOnceAfterRW()", once)]
    if not all(token in splash for token in ("RsCameraShowRaster", "LoadingScreen", "GetRandomSplashScreen")):
        raise ValueError("Unexpected startup splash")
    edit(win,
         # The names went into a write-only array. Subsystem count, bounds and
         # preferences still apply, including changes in the display menu.
         ("static RwSubSystemInfo GsubSysInfo[MAX_SUBSYSTEMS];", ""),
         (names, ""),
         ("if (!RwEngineSetSubSystem(GcurSel))",
          "if (GcurSel != RwEngineGetCurrentSubSystem() && !RwEngineSetSubSystem(GcurSel))"),
         # For a direct menu launch the first present should be the menu.
         # Retain loading artwork when the game skips the frontend entirely.
         (splash, "#ifndef PS2_MENU\n                        if (CollectionFeatures::IiiDemo())\n#endif\n"
                  "                        {\n" + splash + "}\n                        "),
         ("const int limit = FusionOptions::MenuLimit();",
          "const int limit = CMenuManager::m_bStartUpFrontEndRequested ? 0 : FusionOptions::MenuLimit();"),
         (duplicate, "case GS_INIT_FRONTEND:\n\t\t\t\t\t{\n\t\t\t\t\t\t"),
         ("DWORD dwDXVersion;", """void BeginStartupGraphics();
void EndStartupGraphics();
void StartupVideoMemory(DWORD*, DWORD*);
DWORD dwDXVersion;"""),
         ("if (action == 3) {", "if (action == 3) {\n        EndStartupGraphics();"),
         ("#endif\n    HINSTANCE instance = GetModuleHandle(nullptr);",
          "#endif\n    BeginStartupGraphics();\n    HINSTANCE instance = GetModuleHandle(nullptr);"),
         ("dwDXVersion = GetDXVersion();",
          "// PrepareBackend already required the real Direct3DCreate9 export.\n\tdwDXVersion = 0x900;"),
         ("_GetVideoMemInfo(&_dwMemTotalVideo, &_dwMemAvailVideo);",
          "StartupVideoMemory(&_dwMemTotalVideo, &_dwMemAvailVideo);"))
    from . import menu_keys
    menu_keys.patch(src)
