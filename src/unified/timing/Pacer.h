#pragma once
#include <windows.h>
#include <chrono>
#include <cwchar>
#include <thread>

namespace rnc::timing {
// Optional ceiling for the thread submitting the swapchain. Limit the
// intervals between submissions without changing simulation clocks or
// scheduling catch-up frames after a long stall.
inline void pace() noexcept {
    using namespace std::chrono;
    static const auto interval = [] {
        wchar_t value[16]{};
        auto n = GetEnvironmentVariableW(L"RNC_FPS_LIMIT", value, 16);
        wchar_t* end = nullptr;
        auto rate = n && n < 16 ? std::wcstoul(value, &end, 10) : 0;
        return nanoseconds(rate && rate <= 10000 && !*end ? 1000000000LL / rate : 0);
    }();
    if (!interval.count()) return;
    struct Timer {
        HANDLE handle = CreateWaitableTimerExW(nullptr, nullptr,
            CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE);
        steady_clock::time_point last{};
        ~Timer() { if (handle) CloseHandle(handle); }
    };
    thread_local Timer timer;
    auto target = timer.last + interval;
    auto remaining = duration_cast<nanoseconds>(target - steady_clock::now()).count();
    if (remaining > 0) {
        LARGE_INTEGER due{};
        due.QuadPart = -((remaining + 99) / 100);
        if (!timer.handle || !SetWaitableTimer(timer.handle, &due, 0, nullptr, nullptr, FALSE) ||
            WaitForSingleObject(timer.handle, INFINITE) != WAIT_OBJECT_0)
            std::this_thread::sleep_until(target);
    }
    timer.last = steady_clock::now();
}
}
