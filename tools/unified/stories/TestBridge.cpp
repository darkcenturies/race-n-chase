// Run only a synthetic child in a new scratch folder, never a game.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../../../src/unified/RncPlayer.h"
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
    ctx.opaque = &count;
    ctx.onFrame = [](void* p) { ++*static_cast<int*>(p); };
    if (player->run(&ctx) != 42 || count != 6) return 17;
    CloseHandle(semaphore);
    FreeLibrary(dll);
    if (status != 42) {
        std::cerr << "Unexpected child status " << status << '\n';
        return 13;
    }
    return variable(prefix + L"SAVE") == L"unchanged" ? 0 : 14;
}
