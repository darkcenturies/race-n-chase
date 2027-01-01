// Run only a synthetic child in a new scratch folder, never a game.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../../../src/unified/RncPlayer.h"
#include "../../../src/unified/RncWorldState.h"
#include <cstddef>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

namespace {
std::wstring variable(const std::wstring& name)
{
    wchar_t buffer[32768];
    const auto length = GetEnvironmentVariableW(name.c_str(), buffer, 32768);
    return length && length < 32768 ? std::wstring(buffer, length) : std::wstring();
}

int child(const fs::path& self)
{
    const auto folder = self.parent_path();
    const std::wstring prefix = self.filename() == L"reLCS.exe" ? L"LCS_" : L"VCS_";
    BOOL inJob = FALSE;
    if (!IsProcessInJob(GetCurrentProcess(), nullptr, &inJob) || !inJob) return 2;
    if (folder != fs::current_path()) return 3;
    if (variable(prefix + L"DATA") != folder / L"disc data") return 4;
    if (variable(prefix + L"SAVE") != folder / L"my saves") return 5;
    if (!variable(prefix + L"DATA2").empty()) return 6;
    if (variable(L"RW_VK_CACHE_DIR") != folder / L"my saves/cache") return 7;
    auto name = variable(L"RNC_PRESENT_EVENT");
    if (!name.empty()) {
        auto wake = OpenSemaphoreW(SEMAPHORE_MODIFY_STATE, FALSE, name.c_str());
        if (variable(prefix + L"STATE") == L"1") {
            auto emit = [](const std::string& line) {
                DWORD written;
                return WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), line.data(),
                                 static_cast<DWORD>(line.size()), &written, nullptr) && written == line.size();
            };
            const auto tail = prefix == L"LCS_" ? " | peds 9 cars 3" : " health 92 state 3/0 mission 10 | peds 8";
            if (!emit("picture 1 frame 5 time 20 ms game 15 ms | player no 0.00 0.00 0.00 | peds 0\r\n"
                      "picture 2 frame 6 time 40 ms game 30 ms | pla") ||
                !emit(std::string("yer yes -1.50 0.00 120.25") + tail + "\r\n") ||
                !emit("picture 3 frame 7 time 60 ms game 45 ms | player yes nan 0 0 | peds 0\n"
                      "picture 4 frame 8 time 80 ms game 60 ms | player yes 1 2\n") ||
                // Fill more than the pipe capacity before the first present. The
                // reader must drain even while the parent is waiting for frames.
                !emit(std::string(200000, 'x') + "\n")) return 21;
        }
        if (!wake || !ReleaseSemaphore(wake, 6, nullptr)) return 8;
        CloseHandle(wake);
    }
    return 42;
}

struct Scratch {
    fs::path path;
    ~Scratch() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};
} // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc == 1) return child(argv[0]);
    if (argc != 3) return 1;
    SetEnvironmentVariableW(L"RNC_PRESENT_EVENT", nullptr);
    const auto folder = fs::temp_directory_path() / (L"rnc stories \u2603 " +
        std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(folder)) return 8;
    Scratch scratch{folder};
    const bool lcs = std::wstring(argv[2]) == L"lcs";
    const auto prefix = lcs ? std::wstring(L"LCS_") : std::wstring(L"VCS_");
    fs::create_directory(folder / L"disc data");
    fs::copy_file(argv[1], folder / L"player.dll");
    HMODULE dll = LoadLibraryW((folder / L"player.dll").c_str());
    if (!dll) return 9;
    const auto query = reinterpret_cast<RncQueryPlayerFn>(GetProcAddress(dll, "RncQueryPlayer"));
    if (!query) return 10;
    auto player = query();
    const auto version = reinterpret_cast<unsigned(*)()>(GetProcAddress(dll, "RncWorldVersion"));
    if (!version || version() != 1) return 18;
    if (!player || player->game != (lcs ? 4u : 5u) || player->abi != RNC_PLAYER_ABI) return 11;
    auto data = (folder / L"disc data").u8string(), saves = (folder / L"my saves").u8string();
    RncPlayerContext ctx{RNC_PLAYER_ABI, sizeof(RncPlayerContext), data.c_str(), saves.c_str(), nullptr, nullptr};
    if (player->run(nullptr) != ERROR_INVALID_PARAMETER || player->run(&ctx) != ERROR_FILE_NOT_FOUND)
        return 12;
    ctx.onFrame = [](void*) {};
    if (player->run(&ctx) != ERROR_NOT_SUPPORTED) return 15;
    ctx.onFrame = nullptr;
    fs::copy_file(argv[0], folder / (lcs ? L"reLCS.exe" : L"reVCS.exe"));
    for (auto key : {L"DATA", L"DATA2", L"SAVE"})
        SetEnvironmentVariableW((prefix + key).c_str(), L"unchanged");
    const int status = player->run(&ctx);
    auto name = L"Local\\RncTest" + std::to_wstring(GetCurrentProcessId());
    auto semaphore = CreateSemaphoreW(nullptr, 0, LONG_MAX, name.c_str());
    if (!semaphore || !SetEnvironmentVariableW(L"RNC_PRESENT_EVENT", name.c_str())) return 16;
    int count = 0;
    SetEnvironmentVariableW((prefix + L"STATE").c_str(), L"100");
    ctx.size = offsetof(RncPlayerContext, world);
    ctx.opaque = &count;
    ctx.onFrame = [](void* p) { ++*static_cast<int*>(p); };
    if (player->run(&ctx) != 42 || count != 6) return 17;
    RncWorldState world{};
    struct Probe { RncWorldState* world; int seen = 0; } probe{&world};
    ctx.size = sizeof(ctx);
    ctx.world = &world;
    ctx.opaque = &probe;
    ctx.onFrame = [](void* p) {
        auto& probe = *static_cast<Probe*>(p);
        const auto& w = *probe.world;
        if (w.size == sizeof(w) && w.ticks == 2 && w.game_ms == 30 &&
            w.flags == (RNC_WORLD_POSITION_ONLY | RNC_WORLD_PLAYER) &&
            w.position[0] == -1.5f && w.position[1] == 0.f && w.position[2] == 120.25f &&
            w.velocity[0] == 0.f && w.vehicle_model == -1 && !w.vehicle_ticks && !w.mission_ticks)
            ++probe.seen;
    };
    if (player->run(&ctx) != 42 || probe.seen != 6 || world.ticks != 2) return 19;
    if (variable(prefix + L"STATE") != L"100") return 20;
    CloseHandle(semaphore);
    FreeLibrary(dll);
    if (status != 42) {
        std::cerr << "Unexpected child status " << status << '\n';
        return 13;
    }
    return variable(prefix + L"SAVE") == L"unchanged" ? 0 : 14;
}
