// The Stories ports link parts of their code with 32-bit addresses. Keep
// their native EXE process layout, startup order and termination handling.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../RncPlayer.h"
#include "../mods/RncPluginApi.h"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace {
namespace fs = std::filesystem;
#if defined(RNC_lcs)
constexpr uint32_t game = RNC_GAME_LCS;
constexpr auto program = L"reLCS.exe";
constexpr auto prefix = L"LCS_";
#elif defined(RNC_vcs)
constexpr uint32_t game = RNC_GAME_VCS;
constexpr auto program = L"reVCS.exe";
constexpr auto prefix = L"VCS_";
#else
#error Select one Stories game
#endif

using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;

std::vector<wchar_t> environment(const fs::path& data, const fs::path& saves, const fs::path& cache)
{
    // Keep host/other game settings intact. Do not overlay a second disc.
    const std::wstring name(prefix);
    std::vector<std::wstring> values{
        name + L"DATA=" + data.native(), name + L"SAVE=" + saves.native(),
        L"RW_VK_CACHE_DIR=" + cache.native()
    };
    std::unique_ptr<wchar_t, decltype(&FreeEnvironmentStringsW)> block(
        GetEnvironmentStringsW(), FreeEnvironmentStringsW);
    if (!block) return {};
    const auto overlay = name + L"DATA2=";
    for (auto line = block.get(); *line; line += wcslen(line) + 1) {
        if (!_wcsnicmp(line, overlay.c_str(), overlay.size())) continue;
        bool replaced = false;
        for (size_t i = 0; i < 3; ++i) {
            if (!_wcsnicmp(line, values[i].c_str(), values[i].find(L'=') + 1)) replaced = true;
        }
        if (!replaced) values.emplace_back(line);
    }
    std::sort(values.begin(), values.end(), [](const auto& a, const auto& b) {
        return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });
    std::vector<wchar_t> result;
    for (const auto& value : values)
        result.insert(result.end(), value.c_str(), value.c_str() + value.size() + 1);
    result.push_back(0);
    return result;
}

int run(const RncPlayerContext* ctx) try
{
    if (!ctx || ctx->abi != RNC_PLAYER_ABI || ctx->size < sizeof(*ctx) ||
        !ctx->dataUtf8 || !*ctx->dataUtf8 || !ctx->userUtf8 || !*ctx->userUtf8)
        return ERROR_INVALID_PARAMETER;
    // The host creates this semaphore before entering the selected player.
    // The Vulkan layer in the child releases one count per successful present.
    Handle frames(nullptr, CloseHandle);
    if (ctx->onFrame) {
        wchar_t name[128]{};
        auto n = GetEnvironmentVariableW(L"RNC_PRESENT_EVENT", name, 128);
        if (!n || n >= 128) return ERROR_NOT_SUPPORTED;
        frames.reset(OpenSemaphoreW(SYNCHRONIZE, FALSE, name));
        if (!frames) return GetLastError();
    }

    std::wstring path(32768, L'\0');
    const auto length = GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase),
                                           path.data(), static_cast<DWORD>(path.size()));
    if (!length || length >= path.size()) return ERROR_BAD_PATHNAME;
    path.resize(length);
    const auto folder = fs::path(path).parent_path();
    const auto exe = folder / program;
    if (!fs::is_regular_file(exe)) return ERROR_FILE_NOT_FOUND;
    const auto root = fs::u8path(ctx->dataUtf8);
    const auto saves = fs::u8path(ctx->userUtf8);
    if (!root.is_absolute() || !saves.is_absolute() || !fs::is_directory(root))
        return ERROR_BAD_PATHNAME;
    const auto cache = saves / L"cache";
    fs::create_directories(cache);
    auto env = environment(root, saves, cache);
    if (env.empty()) return ERROR_NOT_ENOUGH_MEMORY;

    // Join the job as part of CreateProcess, so a stopped host cannot leave
    // a child running between creation and assignment. Requires Windows 10.
    Handle job(CreateJobObjectW(nullptr, nullptr), CloseHandle);
    if (!job) return GetLastError();
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION policy{};
    policy.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &policy, sizeof policy))
        return GetLastError();
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    if (!bytes) return GetLastError();
    std::vector<unsigned char> storage(bytes);
    auto attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(attributes, 1, 0, &bytes)) return GetLastError();
    std::unique_ptr<std::remove_pointer_t<LPPROC_THREAD_ATTRIBUTE_LIST>, decltype(&DeleteProcThreadAttributeList)>
        cleanup(attributes, DeleteProcThreadAttributeList);
    HANDLE jobs[] = {job.get()};
    if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST,
                                   jobs, sizeof jobs, nullptr, nullptr))
        return GetLastError();
    STARTUPINFOW host{};
    GetStartupInfoW(&host);
    STARTUPINFOEXW info{};
    info.StartupInfo.cb = sizeof info;
    info.StartupInfo.lpDesktop = host.lpDesktop;
    info.lpAttributeList = attributes;
    PROCESS_INFORMATION process{};
    auto command = L"\"" + exe.native() + L"\"";
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW,
                        env.data(), folder.c_str(), &info.StartupInfo, &process))
        return GetLastError();
    Handle child(process.hProcess, CloseHandle);
    CloseHandle(process.hThread);
    bool observed = false;
    if (frames) {
        HANDLE handles[] = {frames.get(), child.get()};
        for (;;) {
            DWORD result = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
            if (result == WAIT_OBJECT_0 + 1) break;
            if (result != WAIT_OBJECT_0) return GetLastError();
            observed = true;
            ctx->onFrame(ctx->opaque);
        }
    } else if (WaitForSingleObject(child.get(), INFINITE) != WAIT_OBJECT_0) return GetLastError();
    DWORD code;
    if (!GetExitCodeProcess(child.get(), &code)) return GetLastError();
    if (!code && frames && !observed) return ERROR_NO_DATA;
    return static_cast<int>(code);
}
catch (const fs::filesystem_error& e) { return e.code().value(); }
catch (...) { return ERROR_GEN_FAILURE; }
} // namespace

extern "C" __declspec(dllexport) const RncPlayer* RncQueryPlayer()
{
    static const RncPlayer player{RNC_PLAYER_ABI, sizeof(RncPlayer), game, run};
    return &player;
}

extern "C" __declspec(dllexport) void RncNeedsPresentRelay() {}
