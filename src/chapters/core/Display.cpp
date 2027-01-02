#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <SDL_syswm.h>
#include <chrono>
#include <cwchar>
#include "Display.h"

namespace {
bool desktop;
int limit=-1, syncMode=-1, anisotropy=-1;

int option(const wchar_t* file, const wchar_t* key, int maximum) {
    wchar_t text[32]{};
    const auto length=GetPrivateProfileStringW(L"Display",key,L"",text,32,file);
    if (!length || length>=31) return -1;
    int result=0;
    for (unsigned i=0; i<length; ++i) {
        if (text[i]<L'0' || text[i]>L'9') return -1;
        result=result*10+(text[i]-L'0');
        if (result>maximum) return -1;
    }
    return result;
}

struct FrameClock {
    using Clock=std::chrono::steady_clock;
    Clock::time_point next{};
    HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                       TIMER_MODIFY_STATE|SYNCHRONIZE);
    ~FrameClock() { if (timer) CloseHandle(timer); }

    void pace(int hz) {
        using namespace std::chrono;
        const auto period=nanoseconds(1000000000LL/hz);
        auto now=Clock::now();
        // Discard old deadlines on restore. Never replay a backlog of frames.
        if (next<=now-period || next>now+period) next=now;
        while (now<next) {
            const auto remaining=duration_cast<nanoseconds>(next-now).count();
            if (remaining>300000) {
                LARGE_INTEGER due{};
                due.QuadPart=-(remaining-150000)/100;
                if (timer && SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE))
                    WaitForSingleObject(timer,static_cast<DWORD>(remaining/1000000+2));
                else
                    Sleep(remaining>2000000 ? 1 : 0);
            } else YieldProcessor();
            now=Clock::now();
        }
        next=(now-next>=period ? now : next)+period;
    }
};
}

void RncDisplayLoad(const wchar_t* file) {
    wchar_t mode[32]{};
    GetPrivateProfileStringW(L"Display",L"Window",L"",mode,32,file);
    desktop=_wcsicmp(mode,L"Desktop")==0;
    limit=option(file,L"FrameLimit",10000);
    syncMode=option(file,L"VSync",1);
    anisotropy=option(file,L"AdaptiveAF",16);
    if (desktop) {
        // Set this before creating any UI. An existing process manifest can
        // reject the process call, so set the chapter UI thread as well.
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    }
}
int RncDisplayDesktop() { return desktop; }
int RncDisplayLimit() { return limit; }
int RncDisplayAnisotropy() { return anisotropy; }
int RncDisplaySync(int chapter) { return syncMode<0 ? chapter : syncMode; }
void RncDisplayAttach(void* handle, int sdl) {
    if (!desktop || !handle) return;
    HWND hwnd=static_cast<HWND>(handle);
    if (sdl) {
        SDL_SysWMinfo info{};
        SDL_VERSION(&info.version);
        if (!SDL_GetWindowWMInfo(static_cast<SDL_Window*>(handle),&info) ||
            info.subsystem!=SDL_SYSWM_WINDOWS) return;
        hwnd=info.info.win.window;
    }
    if (GetWindow(hwnd,GW_OWNER) || (GetWindowLongW(hwnd,GWL_STYLE)&WS_CHILD)) return;
    MONITORINFO mi{};
    mi.cbSize=sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTOPRIMARY),&mi)) return;
    auto ex=GetWindowLongW(hwnd,GWL_EXSTYLE);
    auto style=GetWindowLongW(hwnd,GWL_STYLE);
    // Keep an ordinary, unowned taskbar window even with no title bar.
    SetWindowLongW(hwnd,GWL_EXSTYLE,(ex & ~(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE)) | WS_EX_APPWINDOW);
    SetWindowLongW(hwnd,GWL_STYLE,(style & ~WS_OVERLAPPEDWINDOW) | WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU);
    const auto& r=mi.rcMonitor;
    if (sdl) {
        auto window=static_cast<SDL_Window*>(handle);
        SDL_SetWindowSize(window,r.right-r.left,r.bottom-r.top);
        SDL_SetWindowPosition(window,r.left,r.top);
    }
    SetWindowPos(hwnd,HWND_NOTOPMOST,r.left,r.top,r.right-r.left,r.bottom-r.top,
                 SWP_NOACTIVATE|SWP_FRAMECHANGED|SWP_NOOWNERZORDER);
}
void RncDisplayWait() {
    if (limit<=0) return;
    thread_local FrameClock clock;
    clock.pace(limit);
}
