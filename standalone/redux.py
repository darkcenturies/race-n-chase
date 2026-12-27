"""Install the upstream re3 x64 runtime with the exact player's private symbols."""
from hashlib import sha256
import json
from pathlib import Path
from urllib.request import urlopen
from zipfile import ZipFile

VERSION = "1.6.0"
ARCHIVE = "4553f592b686b7d8e743683f65f54431c8befba51cdee0f61096bb51c06f0e2c"
LICENSE = "baec1109f27ba9165e84f9fcd8000029a54fd108895c53cc4fff4ef76799c7c1"
ASI = "8a43adb99c0da24c25003c0998798fee6756631fcb4e9a1118eb19eac47c64bb"
LIBRARY = "871aaf55ce3fe2cdaa8ed25029270bdefe5186e4"
DEFINITIONS = {
    "gta3": "f236ebb69ce26297cab97e38b9d6db84ad5b592900934edc9c163892a23a7a05",
    "unknown_x64": "4ee45e2c7bb39f5124d2c7c4909bcd1bd554b556f9120104a3572897718f926c",
}
# Original portable archive plug-ins. Replacements, even under the same name,
# may need to run before frontend initialisation.
PLUGINS = {
    "Audio64.cleo": "f0a685e0752c57b33fbb0748038a1c67a38b49f12496dae460f51418c7a23d18",
    "Dylib64.cleo": "dd52f7e7c6968e35da7982feeea51773a738f81a61244c55d65c7c2eb614b169",
    "Events64.cleo": "50776d277701726eb52d84e10f98ae2e842488b6a70d4b5a9e42a16ac5fd9e28",
    "FxtLoader64.cleo": "fa306140788a87d6d59dc32be8a982e173c43db91fea2d31e0a33a9d00b02a23",
    "IdeLoader64.cleo": "5d00acb142b46b853321a34c95fddc796e2e9633d1ee960095736a8ce8b0ee15",
    "IniFiles64.cleo": "1559f0cbbd10a8777e6bab45891ff7e186af3d382284e3910e2c082d711c16b7",
    "Input64.cleo": "1ed1115d5129332ef2061df2717996498e5470610c3a3161e948c1f04eff3ac0",
    "TextLoader64.cleo": "2c9744e3b18023b334fc47525e58a98c42e9190ca476077d2d8cb3e78f2d8cc2",
}


def definitions(cache):
    """Keep the original Sanny Builder files intact. Adapt only the re3 copy."""
    files = {}
    for game, expected in DEFINITIONS.items():
        data = (cache / (game + ".json")).read_bytes()
        if sha256(data).hexdigest() != expected:
            raise ValueError(f"Unverified command definitions: {game}")
        if game == "gta3":
            # Redux 1.6.0 rejects the retail 1.1 tag on re3. All affected
            # commands also declare 1.0. Preserve every command and signature.
            library = json.loads(data)
            for extension in library["extensions"]:
                for command in extension["commands"]:
                    if command.get("versions") == ["1.0", "1.1"]:
                        command["versions"] = ["1.0"]
            data = json.dumps(library, ensure_ascii=False, indent=2).encode("utf-8")
        files[f"cleo/.config/{game}.json"] = data
    return files


def fetch(cache):
    cache.mkdir(parents=True, exist_ok=True)
    for name, url, expected in (
        ("redux.zip", f"https://github.com/cleolibrary/CLEO-Redux/releases/download/{VERSION}/cleo_redux_{VERSION}.x64.zip", ARCHIVE),
        ("redux-license.txt", f"https://raw.githubusercontent.com/cleolibrary/CLEO-Redux/{VERSION}/LICENSE.txt", LICENSE),
        *((game + ".json", f"https://raw.githubusercontent.com/sannybuilder/library/{LIBRARY}/{game}/{game}.json", expected)
          for game, expected in DEFINITIONS.items()),
    ):
        path = cache / name
        if not path.exists():
            with urlopen(url, timeout=60) as response:
                data = response.read()
            if sha256(data).hexdigest() != expected:
                raise ValueError(f"Unverified CLEO Redux download: {name}")
            with path.open("xb") as out:
                out.write(data)
        if sha256(path.read_bytes()).hexdigest() != expected:
            raise ValueError(f"Unverified CLEO Redux input: {name}")


def stage(root, work):
    cache = work / "cache"
    package = cache / "redux.zip"
    license_text = (cache / "redux-license.txt").read_bytes()
    if sha256(package.read_bytes()).hexdigest() != ARCHIVE or sha256(license_text).hexdigest() != LICENSE:
        raise ValueError("Unexpected CLEO Redux release or license")
    with ZipFile(package) as archive:
        files = {f.filename: archive.read(f) for f in archive.infolist() if not f.is_dir()}
    if sha256(files["cleo_redux64.asi"]).hexdigest() != ASI:
        raise ValueError("Unexpected CLEO Redux x64 ASI")
    if any(sha256(files["cleo/cleo_plugins/" + name]).hexdigest() != digest
           for name, digest in PLUGINS.items()):
        raise ValueError("Unexpected CLEO Redux plug-in")
    files["cleo/LICENSE.txt"] = license_text
    files.update(definitions(cache))
    (root / "cleo/cleo_text").mkdir(parents=True, exist_ok=True)
    files["re3.pdb"] = (work / "engine/src/Release/re3.pdb").read_bytes()
    for name, data in files.items():
        dest = root / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        with dest.open("xb") as out:
            out.write(data)
    return {name: sha256(data).hexdigest() for name, data in files.items()}


def patch(src):
    # The upstream re3 integration uses debug symbols to locate script services.
    with (src / "CMakeLists.txt").open("a", encoding="utf-8") as f:
        f.write("""
target_compile_options(re3 PRIVATE /Z7)
target_link_options(re3 PRIVATE /DEBUG:FULL /OPT:REF /OPT:ICF /PDBALTPATH:%_PDB%)
""")
    path = src / "skel/win/win.cpp"
    code = path.read_text("latin1")
    anchor = "    runningProfile = true;"
    if code.count(anchor) != 1:
        raise ValueError("Missing game-session entry")
    code = code.replace(anchor, '''    // Only the child gameplay process owns the VM and the script runtime.
    if (!reduxStartup.prepare()) return 1;
''' + anchor)
    path.write_bytes(schedule_scripts(early_window(code)).encode("latin1"))


def script_runtime():
    """Only defer the stock runtime and ordinary gameplay scripts."""
    plugins = "\n".join(f'        {{L"{name}", "{digest}"}},' for name, digest in PLUGINS.items())
    return r'''
#pragma comment(lib, "crypt32.lib")
namespace {
namespace fs = std::filesystem;

// A failed inspection always keeps the original early startup path.
bool ReduxOriginal(const fs::path& path, const char* sha)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const auto size = input.tellg();
    if (size <= 0 || size > 512*1024) return false;
    std::vector<BYTE> bytes(static_cast<size_t>(size));
    if (!input.seekg(0).read(reinterpret_cast<char*>(bytes.data()), size)) return false;
    BYTE hash[32];
    DWORD length = sizeof(hash);
    if (!CryptHashCertificate(0, CALG_SHA_256, 0, bytes.data(), DWORD(bytes.size()), hash, &length)
        || length != sizeof(hash)) return false;
    const char* hex = "0123456789abcdef";
    for (BYTE b : hash)
        if (*sha++ != hex[b >> 4] || *sha++ != hex[b & 15]) return false;
    return true;
}

bool GameplayScriptsOnly(const fs::path& root)
{
    static const struct { const wchar_t* name; const char* sha; } plugins[] = {
@PLUGINS@
    };
    try {
        if (GetFileAttributesW(root.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return false;
        for (const auto& entry : fs::recursive_directory_iterator(root)) {
            const auto& file = entry.path();
            if (GetFileAttributesW(file.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return false;
            const auto name = file.filename(), dir = file.parent_path();
            if (entry.is_directory()) {
                if (dir == root && (name == L".config" || name == L"cleo_text" || name == L"cleo_plugins"))
                    continue;
                return false;
            }
            if (!entry.is_regular_file()) return false;
            if (dir == root) {
                // In particular, .boot.mjs and .boot.mts need the original boot point.
                if (name == L"LICENSE.txt" || name == L"tsconfig.json") continue;
                if ((name.extension() == L".js" || name.extension() == L".ts") &&
                    name.stem().extension() != L".boot") continue;
            } else if (dir == root / L"cleo_plugins") {
                bool original = false;
                for (const auto& p : plugins)
                    if (name == p.name) original = ReduxOriginal(file, p.sha);
                if (original) continue;
            } else if (dir == root / L".config") {
                if (name == L"gta3.json" || name == L"unknown_x64.json" || name.extension() == L".ts") continue;
                if (name == L"cleo.ini" && ReduxOriginal(file,
                        "5e7575406b6b294f1b6e6d2013f361444c6c5902ca0837b0b8aab5bc3cb04632")) continue;
            }
            return false;
        }
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

struct ReduxStartup {
    wchar_t plugin[32768]{};
    HANDLE asi = INVALID_HANDLE_VALUE, symbols = INVALID_HANDLE_VALUE;
    bool failed = false;

    void release() {
        if (asi != INVALID_HANDLE_VALUE) CloseHandle(asi);
        if (symbols != INVALID_HANDLE_VALUE) CloseHandle(symbols);
        asi = symbols = INVALID_HANDLE_VALUE;
    }

    bool load() {
        if (!plugin[0]) return !failed;
        wchar_t cwd[32768];
        DWORD saved = GetCurrentDirectoryW(32768, cwd);
        wchar_t* name = wcsrchr(plugin, L'\\');
        failed = true;
        if (saved && saved < 32768 && name) {
            *name = 0;
            // Redux resolves its shared script directory during library load.
            if (SetCurrentDirectoryW(plugin)) {
                *name = L'\\';
                HMODULE runtime = LoadLibraryExW(plugin, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
                    LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
                failed = !SetCurrentDirectoryW(cwd) || !runtime;
            }
        }
        plugin[0] = 0;
        release();
        return !failed;
    }

    bool prepare() {
        DWORD length = GetEnvironmentVariableW(L"GTA_COLLECTION_CLEO", plugin, 32768);
        if (!length) return true;
        if (length >= 32768) return false;
        const auto root = fs::path(plugin).parent_path();
        if (!GameplayScriptsOnly(root / L"cleo")) return load();
        // Keep the managed launcher's verified ASI and PDB read-only through
        // the menu interval. If either cannot be held, load immediately.
        asi = CreateFileW(plugin, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        symbols = CreateFileW((root / L"re3.pdb").c_str(), GENERIC_READ, FILE_SHARE_READ,
                              nullptr, OPEN_EXISTING, 0, nullptr);
        if (asi == INVALID_HANDLE_VALUE || symbols == INVALID_HANDLE_VALUE) return load();
        return true;
    }
} reduxStartup;
}
'''.replace("@PLUGINS@", plugins)


def schedule_scripts(code):
    entry = 'extern "C" __declspec(dllexport) int WINAPI CollectionPlay(char *args)'
    run = "    return RunGame(GetModuleHandle(nullptr), args, SW_SHOWNORMAL);"
    if code.count(entry) != 1 or code.count(run) != 1:
        raise ValueError("Missing game-session entry")
    code = "#include <filesystem>\n#include <fstream>\n#include <vector>\n" + code
    code = code.replace(entry, script_runtime() + entry)
    code = code.replace(run, """    const int result = RunGame(GetModuleHandle(nullptr), args, SW_SHOWNORMAL);
    reduxStartup.release(); // Also when the player quits at the menu.
    return reduxStartup.failed ? 1 : result;""")
    # The frontend can load a save directly without entering GS_INIT_PLAYING_GAME.
    # Both paths run synchronously before CGame::Initialise and CTheScripts::Init.
    hook = "ModLoader_InitialiseGame();"
    if code.count(hook) != 2:
        raise ValueError("Expected both the frontend and new-game initialisation paths")
    return code.replace(hook, "if (!reduxStartup.load()) { RsGlobal.quit = TRUE; break; }\n\t\t\t\t\t\t" + hook)


def early_window(code):
    """Create the renderer's own window before synchronous plugin startup."""
    def replace(before, after):
        nonlocal code
        if code.count(before) != 1:
            raise ValueError(f"Unexpected game window startup: {before}")
        code = code.replace(before, after)

    # Avoid dispatching input, device or shutdown events into uninitialised
    # engine services. Only the game thread owns this HWND, including on error.
    proc = "LRESULT CALLBACK\nMainWndProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)\n{"
    progress = Path(__file__).with_name("StartupProgress.inc").read_text(encoding="ascii")
    replace(proc, "extern bool CollectionVerifying();\n" + progress + r'''
static bool startingWindow, startupCancelled;

static bool ServiceStartupWindow()
{
    MSG msg;
    for (int i = 0; i < 32 && PeekMessage(&msg, PSGLOBAL(window), 0, 0, PM_REMOVE); ++i) {
        if (msg.message == WM_QUIT) return false;
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return !startupCancelled;
}

''' + proc + r'''
    if (startingWindow) {
        if (message == WM_CLOSE || message == WM_DESTROY) {
            startupCancelled = true;
            return 0;
        }
        if (message == WM_ERASEBKGND) return 1;
        if (message == WM_PAINT && !CollectionVerifying()) {
            PAINTSTRUCT paint;
            HDC dc = BeginPaint(window, &paint);
            RECT area;
            GetClientRect(window, &area);
            HDC buffer = CreateCompatibleDC(dc);
            HBITMAP image = buffer ? CreateCompatibleBitmap(dc, area.right, area.bottom) : nullptr;
            if (image) {
                HGDIOBJ previous = SelectObject(buffer, image);
                PaintStartup(buffer, area.right, area.bottom);
                BitBlt(dc, 0, 0, area.right, area.bottom, buffer, 0, 0, SRCCOPY);
                SelectObject(buffer, previous);
                DeleteObject(image);
            } else PaintStartup(dc, area.right, area.bottom);
            if (buffer) DeleteDC(buffer);
            EndPaint(window, &paint);
            return 0;
        }
        return DefWindowProc(window, message, wParam, lParam);
    }''')

    # RsInitialize still owns the final campaign title and video mode. Until
    # then use the current profile's saved dimensions, without modifying them.
    anchor = 'extern "C" __declspec(dllexport) int WINAPI CollectionPlay(char *args)'
    replace(anchor, r'''// Called on the profile STA after import, before mounting any providers.
extern "C" __declspec(dllexport) int WINAPI CollectionStartupWindow(int action)
{
    if (action == 3) {
        if (startingWindow && IsWindow(PSGLOBAL(window))) DestroyWindow(PSGLOBAL(window));
        startingWindow = false;
        return 0;
    }
    if (action >= 10000 && action < 17000 && startingWindow) {
        UpdateStartupProgress(action - 10000);
        return !ServiceStartupWindow();
    }
    if (action == 2) return startingWindow && !ServiceStartupWindow();
    if (startingWindow || runningProfile) return 1;
#ifdef RNC_QA
    verifyBeta = action == 1;
#else
    if (action == 1) return 1;
#endif
    HINSTANCE instance = GetModuleHandle(nullptr);
    RsGlobal.ps = &PsGlobal;
    RsGlobal.appName = "Race'n'Chase";
    RsGlobal.maximumWidth = DEFAULT_SCREEN_WIDTH;
    RsGlobal.maximumHeight = DEFAULT_SCREEN_HEIGHT;
    if (!InitApplication(instance)) return 1;
    startupCancelled = false;
    startupProgress = verifyBeta ? -1 : 0;
    startingWindow = true;
    PSGLOBAL(window) = InitInstance(instance);
    if (!PSGLOBAL(window)) return 1;
    PSGLOBAL(instance) = instance;
    if (!CollectionVerifying()) {
        wchar_t ini[32768];
        const DWORD length = GetFullPathNameW(L"re3.ini", 32768, ini, nullptr);
        if (length && length < 32768) {
            const int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
            const int mode = GetPrivateProfileIntW(L"VideoMode", L"Windowed", 1, ini);
            const int w = GetPrivateProfileIntW(L"VideoMode", L"Width", DEFAULT_SCREEN_WIDTH, ini);
            const int h = GetPrivateProfileIntW(L"VideoMode", L"Height", DEFAULT_SCREEN_HEIGHT, ini);
            if (mode == 0 || (w > 0 && h > 0 && w <= sw && h <= sh)) {
                RECT r = {0, 0, mode == 0 ? sw : w, mode == 0 ? sh : h};
                if (mode == 0 || mode == 2)
                    SetWindowLong(PSGLOBAL(window), GWL_STYLE, WS_POPUP);
                else
                    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
                const int width = r.right-r.left, height = r.bottom-r.top;
                SetWindowPos(PSGLOBAL(window), nullptr, (sw-width)/2, (sh-height)/2, width, height,
                             SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            }
        }
        ShowWindow(PSGLOBAL(window), SW_SHOWNORMAL);
        UpdateWindow(PSGLOBAL(window));
    }
    return 0;
}

''' + anchor)
    replace("    // Only the child gameplay process owns the VM and the script runtime.",
            """    if (!startingWindow || !ServiceStartupWindow()) return 1;
    // Only the child gameplay process owns the VM and the script runtime.""")
    replace("    runningProfile = true;", """    if (!ServiceStartupWindow()) return 1;
    runningProfile = true;""")
    replace("} modloader_ctx;", """} modloader_ctx;
    if (startingWindow) UpdateStartupProgress(6000);
    if (startingWindow && !ServiceStartupWindow()) return 1;""")
    # Preserve the non-profile WinMain fallback with its original ordering.
    replace("if( !InitApplication(instance) )", "if( !startingWindow && !InitApplication(instance) )")
    begin = code.index("\tPSGLOBAL(window) = InitInstance(instance);")
    end = code.index("\tPSGLOBAL(instance) = instance;", begin) + len("\tPSGLOBAL(instance) = instance;")
    fallback = "\n".join("\t" + line for line in code[begin:end].splitlines())
    code = code[:begin] + """    if (startingWindow) {
        UpdateStartupProgress(7000);
        SetWindowText(PSGLOBAL(window), RsGlobal.appName);
        if (!ServiceStartupWindow()) { free(argv); return 1; }
        startingWindow = false;
    } else {
""" + fallback + """
    }""" + code[end:]
    return code
