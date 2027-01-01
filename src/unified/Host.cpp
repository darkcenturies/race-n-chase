#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#include "Shelf.h"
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

#pragma comment(lib, "ole32")
#pragma comment(lib, "shell32")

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
    return t.game == Game::LCS && !t.openFormatModule.empty() && !data.empty() && isOpenLcsData(data)
        ? t.openFormatModule.c_str() : t.key.c_str();
}
bool installed(const fs::path& root, const Title& t, const fs::path& data) {
    auto key = adapter(t, data);
    auto folder = root / "engines" / key;
    std::error_code ec;
    return fs::is_regular_file(folder / "player.dll", ec) &&
        (key != t.key || t.program.empty() || fs::is_regular_file(folder / t.program, ec));
}
std::vector<Slot> library(const Selector& ui, const fs::path& root) {
    std::vector<Slot> slots;
    for (const auto& t : ui.titles) {
        auto data = discover(t.game, root, t.key.c_str(), t.folders);
        slots.push_back({data, installed(root, t, data)});
    }
    return slots;
}
const Title* choose(const Selector& ui, std::wstring& profile, fs::path& data) {
    auto root = install();
    auto slots = library(ui, root);
    std::vector<std::wstring> profiles{ui.stock};
    auto directory = root / "profiles";
    if (fs::is_directory(directory)) {
        for (auto& entry : fs::directory_iterator(directory)) {
            if (entry.is_directory() && fs::is_regular_file(entry.path() / "profile.ini"))
                profiles.push_back(entry.path().filename().native());
        }
    }
    std::sort(profiles.begin() + 1, profiles.end());
    auto locate = [&](HWND owner, size_t index) {
        const auto& title = ui.titles.at(index);
        auto selection = pickFolder(owner);
        if (selection.empty()) return;
        const auto checked = checkData(title.game, selection);
        if (!checked.valid) throw std::runtime_error(checked.reason);
        bool ready = installed(root, title, selection);
        saveFolder(root,title.key,selection);
        slots.at(index) = {selection, ready};
    };
    auto choice = showShelf(root, ui, slots, profiles, locate);
    if (!choice) return nullptr;
    if (choice->profile) profile = profiles.at(choice->profile);
    data = slots.at(choice->title).data;
    return &ui.titles.at(choice->title);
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
        env(L"RNC_MOD_PROFILE", t.baseProfile);
        env(L"RNC_CLASSIC_VIEW", t.classicView ? L"1" : L"0");
    } else if (t.game == Game::SA) {
        env(L"GTASA_USER_DIR", user);
        env(L"GTASA_RENDERER", t.renderer);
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
    if (!interactive && AttachConsole(ATTACH_PARENT_PROCESS)) {
        // Preserve pipes and file redirection when run from a terminal.
        FILE* console;
        if (_fileno(stdout) < 0) freopen_s(&console, "CONOUT$", "w", stdout);
        if (_fileno(stderr) < 0) freopen_s(&console, "CONOUT$", "w", stderr);
    }
    try {
        const auto ui = readSelector(install() / "selector.json");
        const auto& titles = ui.titles;
        std::wstring profile;
        const Title* title = nullptr;
        fs::path data, plugin;
        bool check = false;
        if (interactive) {
            title = choose(ui, profile, data);
            if (!title) return 0;
        } else {
            if (argc == 2 && std::wstring(argv[1]) == L"--list") {
                auto slots = library(ui, install());
                for (size_t i = 0; i < slots.size(); ++i)
                    std::wcout << titles[i].key << L"  " << slots[i].status(ui) << L"  "
                               << slots[i].data.lexically_normal().native() << L'\n';
                return 0;
            }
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
