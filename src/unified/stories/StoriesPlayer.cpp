// The Stories ports link parts of their code with 32-bit addresses. Keep
// their native EXE process layout, startup order and termination handling.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../RncPlayer.h"
#include "../WorldFeed.h"
#include "../mods/RncPluginApi.h"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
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

std::vector<wchar_t> environment(const fs::path& data, const fs::path& saves, const fs::path& cache,
                                 bool positions)
{
    // Keep host/other game settings intact. Do not overlay a second disc.
    const std::wstring name(prefix);
    std::vector<std::wstring> values{
        name + L"DATA=" + data.native(), name + L"SAVE=" + saves.native(),
        L"RW_VK_CACHE_DIR=" + cache.native()
    };
    if (positions) values.emplace_back(name + L"STATE=1");
    const auto overrides = values.size();
    std::unique_ptr<wchar_t, decltype(&FreeEnvironmentStringsW)> block(
        GetEnvironmentStringsW(), FreeEnvironmentStringsW);
    if (!block) return {};
    const auto overlay = name + L"DATA2=";
    for (auto line = block.get(); *line; line += wcslen(line) + 1) {
        if (!_wcsnicmp(line, overlay.c_str(), overlay.size())) continue;
        bool replaced = false;
        for (size_t i = 0; i < overrides; ++i) {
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

// Both disc players have a StateLine diagnostic in src/skel/Program.cpp.
// The C runtime may buffer several pictures. Keep only the newest complete
// sample and never treat a presentation as an update of the simulation.
bool consume(std::string_view& text, std::string_view token)
{
    if (text.substr(0, token.size()) != token) return false;
    text.remove_prefix(token.size());
    return true;
}

template<typename T>
bool number(std::string_view& text, T& out)
{
    auto result = std::from_chars(text.data(), text.data() + text.size(), out);
    if (result.ec != std::errc{}) return false;
    text.remove_prefix(result.ptr - text.data());
    return true;
}

struct Positions {
    Handle input{nullptr, CloseHandle}, output{nullptr, CloseHandle}, nullDevice{nullptr, CloseHandle};
    HANDLE inherited[2]{};
    SRWLOCK lock = SRWLOCK_INIT;
    RncWorldState latest{};
    std::thread worker;
    std::atomic<bool> stop{false};

    void sample(std::string_view line)
    {
        uint32_t picture, frame, time, gameMs;
        if (!consume(line, "picture ") || !number(line, picture) || !consume(line, " frame ") ||
            !number(line, frame) || !consume(line, " time ") || !number(line, time) ||
            !consume(line, " ms game ") || !number(line, gameMs) || !consume(line, " ms | player ")) return;
        bool player = consume(line, "yes ");
        if (!player && !consume(line, "no ")) return;
        float x, y, z;
        if (!number(line, x) || !consume(line, " ") || !number(line, y) || !consume(line, " ") ||
            !number(line, z) || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
            !(consume(line, " | peds ") || consume(line, " health "))) return;
        AcquireSRWLockExclusive(&lock);
        RncUpdateWorld(latest, gameMs, player, false, -1, x, y, z, 0, 0, 0);
        latest.flags |= RNC_WORLD_POSITION_ONLY;
        ReleaseSRWLockExclusive(&lock);
    }

    void drain()
    {
        char buffer[8192], line[1024];
        size_t used = 0;
        DWORD n;
        while (!stop && ReadFile(input.get(), buffer, sizeof(buffer), &n, nullptr) && n) {
            for (DWORD i = 0; i < n; ++i) {
                if (buffer[i] == '\n') {
                    if (used < sizeof(line)) sample({line, used});
                    used = 0;
                } else if (used < sizeof(line)) line[used++] = buffer[i];
            }
        }
    }

    void publish(RncWorldState* world)
    {
        AcquireSRWLockShared(&lock);
        *world = latest;
        ReleaseSRWLockShared(&lock);
    }

    bool prepare(STARTUPINFOEXW& info)
    {
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE read, write;
        if (!CreatePipe(&read, &write, &sa, 65536)) return false;
        input.reset(read);
        output.reset(write);
        if (!SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0)) return false;
        auto nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               &sa, OPEN_EXISTING, 0, nullptr);
        if (nul == INVALID_HANDLE_VALUE) return false;
        nullDevice.reset(nul);
        inherited[0] = write;
        inherited[1] = nul;
        info.StartupInfo.dwFlags |= STARTF_USESTDHANDLES;
        info.StartupInfo.hStdOutput = write;
        info.StartupInfo.hStdInput = info.StartupInfo.hStdError = nul;
        if (!UpdateProcThreadAttribute(info.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                       inherited, sizeof(inherited), nullptr, nullptr)) return false;
        latest.size = sizeof(latest);
        latest.vehicle_model = -1;
        latest.flags = RNC_WORLD_POSITION_ONLY;
        worker = std::thread(&Positions::drain, this);
        return true;
    }

    void finish()
    {
        output.reset();
        if (!worker.joinable()) return;
        // EOF follows child exit. Also handle a failed launch, an early return
        // or a descendant still holding a copy of the output handle.
        while (WaitForSingleObject(worker.native_handle(), 100) == WAIT_TIMEOUT) {
            stop = true;
            CancelSynchronousIo(worker.native_handle());
        }
        worker.join();
    }
    ~Positions() { finish(); }
};

int run(const RncPlayerContext* ctx) try
{
    if (!ctx || ctx->abi != RNC_PLAYER_ABI || ctx->size < offsetof(RncPlayerContext, world) ||
        !ctx->dataUtf8 || !*ctx->dataUtf8 || !ctx->userUtf8 || !*ctx->userUtf8)
        return ERROR_INVALID_PARAMETER;
    auto world = ctx->size >= sizeof(*ctx) ? ctx->world : nullptr;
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
    auto env = environment(root, saves, cache, world != nullptr);
    if (env.empty()) return ERROR_NOT_ENOUGH_MEMORY;

    // Join the job as part of CreateProcess, so a stopped host cannot leave
    // a child running between creation and assignment. Requires Windows 10.
    Positions positions;
    Handle job(CreateJobObjectW(nullptr, nullptr), CloseHandle);
    if (!job) return GetLastError();
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION policy{};
    policy.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &policy, sizeof policy))
        return GetLastError();
    SIZE_T bytes = 0;
    DWORD attributeCount = world ? 2 : 1;
    InitializeProcThreadAttributeList(nullptr, attributeCount, 0, &bytes);
    if (!bytes) return GetLastError();
    std::vector<unsigned char> storage(bytes);
    auto attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(attributes, attributeCount, 0, &bytes)) return GetLastError();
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
    if (world && !positions.prepare(info)) return GetLastError();
    PROCESS_INFORMATION process{};
    auto command = L"\"" + exe.native() + L"\"";
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, world != nullptr,
                        CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW,
                        env.data(), folder.c_str(), &info.StartupInfo, &process))
        return GetLastError();
    Handle child(process.hProcess, CloseHandle);
    positions.output.reset();
    positions.nullDevice.reset();
    CloseHandle(process.hThread);
    bool observed = false;
    if (frames) {
        HANDLE handles[] = {frames.get(), child.get()};
        for (;;) {
            DWORD result = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
            if (result == WAIT_OBJECT_0 + 1) break;
            if (result != WAIT_OBJECT_0) return GetLastError();
            observed = true;
            if (world) positions.publish(world);
            ctx->onFrame(ctx->opaque);
        }
    } else if (WaitForSingleObject(child.get(), INFINITE) != WAIT_OBJECT_0) return GetLastError();
    DWORD code;
    if (!GetExitCodeProcess(child.get(), &code)) return GetLastError();
    if (world) {
        positions.finish();
        positions.publish(world);
    }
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
extern "C" __declspec(dllexport) unsigned RncWorldVersion() { return 1; }
