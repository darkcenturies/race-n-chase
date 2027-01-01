#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <commctrl.h>
#include <iostream>
#include <fstream>
#include <vector>
#include <stdexcept>
#include <cstdlib>
#include "GameData.h"
#include "RncPlayer.h"
#include "RncWorldState.h"
#include "Selector.h"
#include "Runtime.h"
#include <algorithm>
#include <memory>

#pragma comment(lib, "comctl32")
#pragma comment(lib, "ole32")
#pragma comment(lib, "shell32")
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

using namespace rnc::unified;
namespace fs = std::filesystem;
namespace {
using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
fs::path install() {
    wchar_t file[32768];
    const auto n = GetModuleFileNameW(nullptr, file, ARRAYSIZE(file));
    if (!n || n >= ARRAYSIZE(file)) throw std::runtime_error("Cannot locate reGTA.");
    return fs::path(file).parent_path();
}
void env(const wchar_t* key, const fs::path& value) {
    if (_wputenv_s(key, value.c_str())) throw std::runtime_error("Cannot initialize the player environment.");
}
const wchar_t* adapter(const Title& t, const fs::path& data) {
    return t.game == Game::LCS && !data.empty() && isOpenLcsData(data) ? L"openlcs" : t.key.c_str();
}
const Title* choose(const Selector& ui, std::wstring& profile, bool list = false) {
    const auto& titles = ui.titles;
    std::vector<TASKDIALOG_BUTTON> buttons;
    std::vector<std::wstring> labels;
    labels.reserve(std::size(titles));
    for (const auto& t : titles) {
        const auto data = discover(t.game, install(), t.key.c_str(), t.folders);
        const bool available = fs::is_regular_file(install() / "engines" / adapter(t, data) / "player.dll");
        const auto& status = data.empty() ? ui.missing : available ? ui.ready : ui.unavailable;
        if (list) {
            std::wcout << t.key << L"  " << status << L"  " << data.lexically_normal().native() << L'\n';
            continue;
        }
        labels.push_back(std::wstring(t.label) + L"\n" + status);
        buttons.push_back({100 + static_cast<int>(t.id), labels.back().c_str()});
    }
    if (list) return nullptr;
    std::vector<std::wstring> profiles{ui.stock};
    auto directory = install() / "profiles";
    if (fs::is_directory(directory)) {
        for (auto& entry : fs::directory_iterator(directory)) {
            if (entry.is_directory() && fs::is_regular_file(entry.path() / "profile.ini"))
                profiles.push_back(entry.path().filename().native());
        }
    }
    std::sort(profiles.begin() + 1, profiles.end());
    std::vector<TASKDIALOG_BUTTON> options;
    for (const auto& name : profiles)
        options.push_back({1000 + static_cast<int>(options.size()), name.c_str()});
    TASKDIALOGCONFIG c{};
    c.cbSize = sizeof(c);
    c.pszWindowTitle = ui.window.c_str();
    c.pszMainInstruction = ui.heading.c_str();
    c.pszContent = ui.hint.c_str();
    c.cRadioButtons = static_cast<UINT>(options.size());
    c.pRadioButtons = options.data();
    c.nDefaultRadioButton = options.front().nButtonID;
    c.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION;
    c.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    c.pButtons = buttons.data();
    c.cButtons = static_cast<UINT>(buttons.size());
    int choice = 0, selected = 0;
    if (FAILED(TaskDialogIndirect(&c, &choice, &selected, nullptr)))
        throw std::runtime_error("Unable to open the game selector.");
    if (selected > 1000) profile = profiles.at(selected - 1000);
    for (const auto& t : titles) if (choice == static_cast<int>(t.id) + 100) return &t;
    return nullptr;
}
fs::path pickFolder() {
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        throw std::runtime_error("Could not open folder picker.");
    dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    fs::path path;
    IShellItem* item = nullptr;
    if (SUCCEEDED(dialog->Show(nullptr)) && SUCCEEDED(dialog->GetResult(&item))) {
        PWSTR dir = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &dir))) {
            path = dir;
            CoTaskMemFree(dir);
        }
        item->Release();
    }
    dialog->Release();
    return path;
}
fs::path configuredData(const Title& title) {
    const auto file = install() / "userfiles" / title.key / "data-root.txt";
    if (!(GetAsyncKeyState(VK_SHIFT) & 0x8000)) {
        auto saved = discover(title.game, install(), title.key.c_str(), title.folders);
        if (!saved.empty()) return saved;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        throw std::runtime_error("Failed to initialize the folder picker.");
    auto selection = pickFolder();
    CoUninitialize();
    if (selection.empty()) return {};
    const auto checked = checkData(title.game, selection);
    if (!checked.valid) throw std::runtime_error(checked.reason);
    fs::create_directories(file.parent_path());
    std::ofstream out(file);
    if (!(out << selection.u8string() << std::endl))
        throw std::runtime_error("Cannot save the game folder. Use a writable installation.");
    return selection;
}
void frame(void* state) { static_cast<PluginSet*>(state)->frame(); }

int launch(const Title& t, const fs::path& data, const fs::path& plugin, bool check, const std::wstring& profileName) {
    auto root = install();
    const auto key = adapter(t, data);
    auto engine = root / "engines" / key;
    auto user = root / "userfiles" / key;
    auto result = checkData(t.game, data);
    if (!result.valid) throw std::runtime_error(result.reason);
    auto profile = readProfile(root, profileName);
    auto render = readRenderSettings(profile.renderSettings);
    if (!plugin.empty()) profile.plugins.push_back(plugin);
    if (check) {
        std::cout << "Data layout and profile accepted. No engine or plugins loaded.\n";
        return 0;
    }
    if (!fs::is_regular_file(engine / "player.dll"))
        throw std::runtime_error("The game data was recognized. This build has no installed player module for it.");
    if (t.game == Game::III && (data.string().size() >= MAX_PATH || user.string().size() >= MAX_PATH))
        throw std::runtime_error("The GTA III module needs shorter paths.");
    fs::create_directories(user);
    fs::current_path(engine);
    if (t.game == Game::III) {
        env(L"GTA_COLLECTION_ORIGINAL", data);
        env(L"GTA_COLLECTION_USERFILES", user);
        env(L"GTA_COLLECTION_CACHE", {});
        env(L"RNC_MOD_PROFILE", t.legacyProfile);
        env(L"RNC_CLASSIC_VIEW", L"1");
    } else if (t.game == Game::SA) {
        env(L"GTASA_USER_DIR", user);
        env(L"GTASA_RENDERER", L"vulkan");
    }
    // Separate players export a capability flag. No game-name test is
    // needed for relaying successful presents to the host thread.
    // Load only the selected module from the installation. Game data is never
    // searched for code. Keep the module resident through process shutdown.
    auto module = LoadLibraryExW((engine / "player.dll").c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) throw std::runtime_error("Cannot load player.dll or a dependency (Windows error " +
                                          std::to_string(GetLastError()) + ").");
    auto query = reinterpret_cast<RncQueryPlayerFn>(GetProcAddress(module, "RncQueryPlayer"));
    auto* player = query ? query() : nullptr;
    if (!player || player->abi != RNC_PLAYER_ABI || player->size < sizeof(RncPlayer) ||
        player->game != t.id || !player->run)
        throw std::runtime_error("Wrong game or incompatible player interface.");
    const auto data8 = data.u8string(), user8 = user.u8string();
    using WorldVersion = unsigned (*)();
    auto version = reinterpret_cast<WorldVersion>(GetProcAddress(module, "RncWorldVersion"));
    RncWorldState world{};
    PluginSet mods;
    world.size = sizeof(world);
    world.vehicle_model = -1;
    auto* feed = version && version() == 1 ? &world : nullptr;
    mods.load(profile, t.id, data, user, !plugin.empty(), feed);
    profile.fpsLimit = mods.fpsLimit();
    const bool relay = !mods.empty() && GetProcAddress(module, "RncNeedsPresentRelay");
    Handle semaphore(nullptr, CloseHandle);
    if (relay) {
        GUID guid{};
        wchar_t token[40]{};
        if (FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, token, 40))
            throw std::runtime_error("Cannot initialize frame relay.");
        const auto name = std::wstring(L"Local\\RncFrame") + token;
        auto event = CreateSemaphoreW(nullptr, 0, LONG_MAX, name.c_str());
        const auto error = GetLastError();
        semaphore.reset(event);
        if (!event || error == ERROR_ALREADY_EXISTS) throw std::runtime_error("Cannot create frame relay.");
        env(L"RNC_PRESENT_EVENT", name);
    }
    configureLayer(root, profile, render, relay);
    RncPlayerContext ctx{RNC_PLAYER_ABI, sizeof(RncPlayerContext), data8.c_str(), user8.c_str(),
                         mods.empty() ? nullptr : frame, &mods, mods.empty() ? nullptr : feed};
    auto code = player->run(&ctx);
    if (relay && code == ERROR_NO_DATA)
        throw std::runtime_error("No Vulkan frames received from player.");
    return code;
}
}

int wmain(int argc, wchar_t** argv) {
    const bool interactive = argc == 1;
    try {
        const auto ui = readSelector(install() / "selector.json");
        const auto& titles = ui.titles;
        std::wstring profile;
        const Title* title = nullptr;
        fs::path data, plugin;
        bool check = false;
        if (interactive) {
            DWORD consoleOwner;
            if (GetConsoleWindow() && GetConsoleProcessList(&consoleOwner, 1) == 1)
                FreeConsole();
            title = choose(ui, profile);
            if (!title) return 0;
            data = configuredData(*title);
            if (data.empty()) return 0;
        } else {
            if (argc == 2 && std::wstring(argv[1]) == L"--list") { choose(ui, profile, true); return 0; }
            for (int i = 1; i < argc; ++i) {
                std::wstring arg = argv[i];
                if (arg == L"--check" && !check) { check = true; continue; }
                if (arg == L"--help") {
                    std::cout << "reGTA --list\nreGTA --game KEY [--data FOLDER] [--profile NAME | --plugin ABSOLUTE_DLL] [--check]\n";
                    return 0;
                }
                if (++i == argc || !*argv[i]) throw std::runtime_error("Missing option value.");
                if (arg == L"--game" && !title) {
                    for (const auto& t : titles) if (!_wcsicmp(t.key.c_str(), argv[i])) title = &t;
                    if (!title) throw std::runtime_error("Unknown game.");
                } else if (arg == L"--data" && data.empty()) data = argv[i];
                else if (arg == L"--profile" && profile.empty()) profile = argv[i];
                else if (arg == L"--plugin" && plugin.empty()) plugin = argv[i];
                else throw std::runtime_error("Unknown or duplicate option.");
            }
        }
        if (title && data.empty()) data = discover(title->game, install(), title->key.c_str(), title->folders);
        if (title && data.empty()) throw std::runtime_error("No unique matching data folder found. Supply --data FOLDER.");
        if (!title || (!plugin.empty() && (check || !profile.empty() || !plugin.is_absolute())))
            throw std::runtime_error("Invalid selection. Use --help for options.");
        return launch(*title, fs::canonical(data), plugin, check, profile);
    } catch (const std::exception& e) {
        if (interactive) MessageBoxA(nullptr, e.what(), nullptr, MB_OK | MB_ICONERROR);
        else std::cerr << e.what() << '\n';
        return 2;
    }
}
