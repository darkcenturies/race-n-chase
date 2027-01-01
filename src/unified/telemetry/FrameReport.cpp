#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define RNC_BUILD_PLUGIN
#include "../mods/RncPluginApi.h"
#include "../RncWorldState.h"

#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <iomanip>
#include <memory>
#include <sstream>
#include <string>

namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
constexpr size_t capacity = 1u << 20; // Bounded 8 MiB. No per-frame allocations.

struct Report {
    const RncSession* session = nullptr;
    HANDLE output = INVALID_HANDLE_VALUE;
    Clock::time_point started;
    std::unique_ptr<double[]> samples{new double[capacity]};
    uint64_t callbacks{}, valid{}, rejected{}, steps{};
    double span{};
    bool playerSeen{};
    ~Report() {
        if (output != INVALID_HANDLE_VALUE) CloseHandle(output);
    }
    bool write(const std::string& text) const {
        DWORD written = 0;
        return text.size() <= MAXDWORD &&
               WriteFile(output, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) &&
               written == text.size();
    }
};

std::string stamp(const SYSTEMTIME& time, bool compact) {
    std::ostringstream s;
    s << std::setfill('0') << std::setw(4) << time.wYear
      << (compact ? "" : "-") << std::setw(2) << time.wMonth
      << (compact ? "" : "-") << std::setw(2) << time.wDay
      << (compact ? "-" : "T") << std::setw(2) << time.wHour
      << (compact ? "" : ":") << std::setw(2) << time.wMinute
      << (compact ? "" : ":") << std::setw(2) << time.wSecond
      << (compact ? "-" : ".") << std::setw(3) << time.wMilliseconds
      << (compact ? "" : "Z");
    return s.str();
}

int start(const RncSession* session, void** state) try {
    if (!state) return 0;
    *state = nullptr;
    if (!session || session->size < offsetof(RncSession, profile_root) ||
        session->version != RNC_PLUGIN_ABI || !session->user_root) return 0;
    const auto root = fs::u8path(session->user_root);
    if (!root.is_absolute() || !fs::is_directory(root)) return 0;
    const auto folder = root / "reports";
    fs::create_directories(folder);
    const auto flags = GetFileAttributesW(folder.c_str());
    if (flags == INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_REPARSE_POINT)) return 0;
    auto report = std::make_unique<Report>();
    report->session = session;
    SYSTEMTIME now{};
    GetSystemTime(&now);
    const auto name = "frame-" + stamp(now, true) + "-p" + std::to_string(GetCurrentProcessId()) + "-";
    for (uint32_t n = 0; ; ++n) {
        const auto file = folder / (name + std::to_string(n) + ".txt");
        report->output = CreateFileW(file.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                     CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (report->output != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_FILE_EXISTS || n == UINT32_MAX) return 0;
    }
    std::string profile = session->profile ? session->profile : "";
    for (auto& ch : profile) if (ch == '\r' || ch == '\n') ch = ' ';
    std::ostringstream text;
    text << "Frame report v1\n"
         << "scope=Engine callback intervals including menus and loading when callbacks run\n"
         << "measurement=Callback wall time, independent of GPU presents and display refresh\n"
         << "game_id=" << session->game_id << "\nprofile=" << profile
         << "\nstart_utc=" << stamp(now, false) << '\n';
    if (session->size >= sizeof(RncSession)) {
        text << "fps_limit=" << session->fps_limit << "\nplugin_logic_hz=" << session->logic_hz
             << "\nmax_plugin_steps_per_callback=" << session->max_steps << '\n';
    }
    if (!report->write(text.str())) return 0;
    report->started = Clock::now();
    *state = report.release();
    return 1;
} catch (...) { return 0; }

void frame(void* state, uint64_t, double seconds) {
    auto& report = *static_cast<Report*>(state);
    if (report.session->size >= sizeof(RncSession))
        report.steps += report.session->logic_steps;
    if (report.session->size >= sizeof(RncSession) && report.session->world &&
        report.session->world->size >= sizeof(RncWorldState))
        report.playerSeen |= (report.session->world->flags & RNC_WORLD_PLAYER) != 0;
    if (!report.callbacks++) return; // First callback has no preceding interval.
    if (!std::isfinite(seconds) || seconds <= 0.) {
        ++report.rejected;
        return;
    }
    report.samples[report.valid++ % capacity] = seconds;
    report.span += seconds;
}

void stop(void* state) try {
    std::unique_ptr<Report> report(static_cast<Report*>(state));
    if (!report) return;
    const double elapsed = std::chrono::duration<double>(Clock::now() - report->started).count();
    SYSTEMTIME now{};
    GetSystemTime(&now);
    std::ostringstream text;
    text << std::fixed << std::setprecision(6)
         << "stop_utc=" << stamp(now, false)
         << "\nsession_wall_seconds=" << elapsed
         << "\ncallbacks=" << report->callbacks
         << "\nvalid_intervals=" << report->valid
         << "\ninvalid_intervals=" << report->rejected
         << "\ncallback_wall_seconds=" << report->span
         << "\nplugin_logic_steps=";
    if (report->session->size >= sizeof(RncSession)) text << report->steps;
    else text << "unavailable";
    if (report->session->size >= sizeof(RncSession) && report->session->world &&
        report->session->world->size >= sizeof(RncWorldState)) {
        const auto& w = *report->session->world;
        text << "\nplayer_seen=" << report->playerSeen;
        if (w.flags & RNC_WORLD_POSITION_ONLY)
            text << "\nworld_source=position_samples\nlatest_game_ms=" << w.game_ms;
        else
            text << "\nworld_source=simulation\nworld_ticks=" << w.ticks
                 << "\nvehicle_ticks=" << w.vehicle_ticks << "\nmission_ticks=" << w.mission_ticks;
    }
    const auto n = static_cast<size_t>(std::min<uint64_t>(capacity, report->valid));
    text << "\npercentile_scope=Most recent valid intervals, nearest rank p95 and p99"
         << "\npercentile_intervals=" << n << '\n';
    if (n) {
        auto* samples = report->samples.get();
        std::sort(samples, samples + n);
        const double median = (samples[(n - 1) / 2] + samples[n / 2]) * .5;
        text << "median_ms=" << median * 1000.
             << "\np95_ms=" << samples[(95 * n - 1) / 100] * 1000.
             << "\np99_ms=" << samples[(99 * n - 1) / 100] * 1000.
             << "\nmedian_fps_from_interval=" << 1. / median
             << "\nmean_callback_fps=" << report->valid / report->span << '\n';
    } else {
        text << "median_ms=unavailable\np95_ms=unavailable\np99_ms=unavailable\n"
             << "median_fps_from_interval=unavailable\nmean_callback_fps=unavailable\n";
    }
    text << "complete=1\n";
    if (!report->write(text.str())) OutputDebugStringA("Frame report write failed.\n");
} catch (...) { OutputDebugStringA("Unable to finalize frame report.\n"); }
} // namespace

extern "C" const RncPlugin* RncQueryPlugin(uint32_t version) {
    static const RncPlugin descriptor{
        sizeof(RncPlugin), RNC_PLUGIN_ABI, UINT32_MAX, start, frame, stop
    };
    return version == RNC_PLUGIN_ABI ? &descriptor : nullptr;
}
