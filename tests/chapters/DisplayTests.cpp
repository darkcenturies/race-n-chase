// Window tests use only an unswitched, private desktop. No game inputs.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define SDL_MAIN_HANDLED
#include <windows.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <chrono>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "Display.h"

static void check(bool result, int line) {
    if (!result) {
        std::fprintf(stderr,"display check failed line %d, Win32 %lu, SDL %s\n",line,GetLastError(),SDL_GetError());
        std::exit(1);
    }
}
#define REQUIRE(expr) check(!!(expr),__LINE__)

static std::wstring nameOf(HDESK desk) {
    wchar_t text[256]{};
    DWORD size{};
    REQUIRE(desk && GetUserObjectInformationW(desk,UOI_NAME,text,sizeof(text),&size));
    return text;
}

static void isolated(HWND window=nullptr) {
    auto desk=GetThreadDesktop(GetCurrentThreadId());
    auto active=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
    REQUIRE(nameOf(desk)!=nameOf(active));
    CloseDesktop(active);
    if (window) {
        auto thread=GetWindowThreadProcessId(window,nullptr);
        REQUIRE(thread && nameOf(GetThreadDesktop(thread))==nameOf(desk));
    }
}

static void verify(HWND w, HWND other) {
    isolated(w);
    REQUIRE(!IsWindowVisible(w));
    REQUIRE(!GetWindow(w,GW_OWNER));
    auto style=GetWindowLongW(w,GWL_STYLE);
    auto ex=GetWindowLongW(w,GWL_EXSTYLE);
    REQUIRE((style&WS_POPUP) && !(style&(WS_CAPTION|WS_THICKFRAME|WS_CHILD)));
    REQUIRE((ex&WS_EX_APPWINDOW) && !(ex&(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE)));
    MONITORINFO m{};
    m.cbSize=sizeof(m);
    RECT client{};
    REQUIRE(GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONULL),&m));
    REQUIRE(GetClientRect(w,&client));
    std::printf("client %ld x %ld vs desktop %ld x %ld\n",client.right,client.bottom,m.rcMonitor.right-m.rcMonitor.left,m.rcMonitor.bottom-m.rcMonitor.top);
    REQUIRE(client.right==m.rcMonitor.right-m.rcMonitor.left);
    REQUIRE(client.bottom==m.rcMonitor.bottom-m.rcMonitor.top);
    ShowWindow(w,SW_SHOWNOACTIVATE);
    ShowWindow(other,SW_SHOWNOACTIVATE);
    using namespace std::chrono;
    steady_clock::duration worst{};
    for (int i=0; i<10; ++i) {
        isolated(w);
        SetActiveWindow(other);
        REQUIRE(GetActiveWindow()==other && !IsIconic(w) && IsWindowVisible(w));
        const auto start=steady_clock::now();
        SetActiveWindow(w);
        const auto elapsed=steady_clock::now()-start;
        if (elapsed>worst) worst=elapsed;
        REQUIRE(GetActiveWindow()==w && !IsIconic(w));
        REQUIRE(GetWindowLongW(w,GWL_EXSTYLE)&WS_EX_APPWINDOW);
    }
    std::printf("10 activation round trips, taskbar styles retained, slowest SetActiveWindow %.3f ms\n",
                duration<double,std::milli>(worst).count());
    isolated(w);
}

int wmain(int argc, wchar_t** argv) {
    REQUIRE(argc==4);
    auto name=L"chapter-display-test-"+std::to_wstring(GetCurrentProcessId());
    auto desk=CreateDesktopW(name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);
    REQUIRE(desk);
    std::thread ui([&] {
        REQUIRE(SetThreadDesktop(desk));
        isolated();
        RncDisplayLoad(argv[2]);
        REQUIRE(!RncDisplayDesktop() && RncDisplayLimit()==-1 && RncDisplaySync(1)==1 && !RncDisplaySync(0));
        RncDisplayLoad(argv[3]);
        REQUIRE(!RncDisplayDesktop() && RncDisplayLimit()==0 && RncDisplaySync(0));
        RncDisplayLoad(argv[1]);
        REQUIRE(RncDisplayDesktop() && RncDisplayLimit()==165 && !RncDisplaySync(1));
        auto create=[] {
            return CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"test",WS_OVERLAPPEDWINDOW,
                                   0,0,640,480,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        };
        HWND other=create(), w=create();
        REQUIRE(other && w);
        isolated(other);
        RncDisplayAttach(w,0);
        verify(w,other);
        DestroyWindow(w);
        SDL_SetMainReady();
        REQUIRE(SDL_Init(SDL_INIT_VIDEO)==0);
        auto sdl=SDL_CreateWindow("test",0,0,640,480,SDL_WINDOW_HIDDEN|SDL_WINDOW_BORDERLESS);
        REQUIRE(sdl);
        SDL_SysWMinfo info{};
        SDL_VERSION(&info.version);
        REQUIRE(SDL_GetWindowWMInfo(sdl,&info));
        RncDisplayAttach(sdl,1);
        verify(info.info.win.window,other);
        SDL_DestroyWindow(sdl);
        SDL_Quit();
        DestroyWindow(other);
        isolated();
    });
    ui.join();
    REQUIRE(CloseDesktop(desk));
    using namespace std::chrono;
    RncDisplayWait();
    auto start=steady_clock::now();
    for (int i=0;i<165;++i) RncDisplayWait();
    auto elapsed=duration<double>(steady_clock::now()-start).count();
    std::printf("165 presentation intervals in %.4f seconds\n",elapsed);
    REQUIRE(elapsed>0.985 && elapsed<1.5);
}
