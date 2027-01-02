// Real same-process Windows message queues and device registrations.
// Supply only synthetic relative motion and simulated foreground state.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define SDL_MAIN_HANDLED
#include <windows.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <string>
#include <thread>

static void check(bool valid,int line) {
    if (!valid) {
        std::fprintf(stderr,"mouse observer test failed at %d, Windows %lu\n",line,GetLastError());
        std::abort();
    }
}
#define REQUIRE(expr) check(!!(expr),__LINE__)

static std::atomic<HWND> fakeForeground;
static SDL_Window* sdlFocus;
static SDL_Window* testFocus() { return sdlFocus; }
static HWND testForeground() { return fakeForeground.load(); }
static UINT testRead(HRAWINPUT packet,UINT command,void* out,UINT* length,UINT header) {
    REQUIRE(command==RID_INPUT && header==sizeof(RAWINPUTHEADER) && *length>=sizeof(RAWINPUT));
    const auto tag=reinterpret_cast<ULONG_PTR>(packet);
    auto& input=*static_cast<RAWINPUT*>(out);
    input.header.dwType=tag==2 ? RIM_TYPEKEYBOARD : RIM_TYPEMOUSE;
    input.header.dwSize=sizeof(RAWINPUT);
    input.data.mouse.usFlags=tag==3 ? MOUSE_MOVE_ABSOLUTE : MOUSE_MOVE_RELATIVE;
    input.data.mouse.lLastX=3;
    input.data.mouse.lLastY=-2;
    return tag==4 ? UINT(-1) : tag==5 ? sizeof(RAWINPUTHEADER) : sizeof(RAWINPUT);
}
#define GetRawInputData testRead
#define GetForegroundWindow testForeground
#define SDL_GetKeyboardFocus testFocus
#include "RawMouse.cpp"
#undef GetForegroundWindow
#undef SDL_GetKeyboardFocus
#undef GetRawInputData

static std::wstring desktopName(HDESK desk) {
    wchar_t text[256]{};
    DWORD size{};
    REQUIRE(desk && GetUserObjectInformationW(desk,UOI_NAME,text,sizeof(text),&size));
    return text;
}
static void isolated(HDESK desk) {
    HDESK active=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
    REQUIRE(desktopName(active)!=desktopName(desk));
    REQUIRE(desktopName(GetThreadDesktop(GetCurrentThreadId()))==desktopName(desk));
    CloseDesktop(active);
}
static HWND hidden(HDESK desk) {
    isolated(desk);
    HWND h=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
    REQUIRE(h && !IsWindowVisible(h));
    REQUIRE(desktopName(GetThreadDesktop(GetWindowThreadProcessId(h,nullptr)))==desktopName(desk));
    return h;
}
static void bindMouse(HWND receiver) {
    RAWINPUTDEVICE d{1,2,receiver ? 0u : RIDEV_REMOVE,receiver};
    REQUIRE(RegisterRawInputDevices(&d,1,sizeof(d)));
}
static void expect(int packets) {
    float x=0,y=0;
    RncRawPreview(&x,&y);
    REQUIRE(x==3.f*packets && y==-2.f*packets);
}
static void deliver(HWND ownerWindow,LPARAM value,int before) {
    MSG msg{};
    REQUIRE(PostMessageW(ownerWindow,WM_INPUT,RIM_INPUT,value));
    for (int i=0;i<2;++i) {
        REQUIRE(PeekMessageW(&msg,ownerWindow,WM_INPUT,WM_INPUT,PM_NOREMOVE));
        expect(before);
    }
    REQUIRE(PeekMessageW(&msg,ownerWindow,WM_INPUT,WM_INPUT,PM_REMOVE));
    REQUIRE(msg.hwnd==ownerWindow && msg.message==WM_INPUT && msg.wParam==RIM_INPUT && msg.lParam==value);
}
int main() {
    const auto name=L"RncRawTest"+std::to_wstring(GetCurrentProcessId());
    auto desk=CreateDesktopW(name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);
    REQUIRE(desk);
    std::thread ui([&]{
        REQUIRE(SetThreadDesktop(desk));
        HWND game=hidden(desk), other=hidden(desk);
        fakeForeground=game;
        bindMouse(game);
        RncRawStep(game,0,0,1);
        REQUIRE(observer.listener && !running && registration(game)==Owner::Self);
        deliver(game,1,0);
        expect(1);
        deliver(game,1,1);
        for (int i=2;i<=5;++i) deliver(game,i,2);
        deliver(other,1,2);
        expect(2);
        RncRawStep(game,6,-4,1);
        expect(0);
        fakeForeground=other;
        deliver(game,1,0);
        fakeForeground=game;
        expect(0);

        // A device owner can move to a separate input thread while playing.
        HANDLE ready=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        HANDLE next=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        REQUIRE(ready && next);
        HWND recipient=nullptr;
        std::thread device([&]{
            REQUIRE(SetThreadDesktop(desk));
            recipient=hidden(desk);
            bindMouse(recipient);
            SetEvent(ready);
            REQUIRE(WaitForSingleObject(next,3000)==WAIT_OBJECT_0);
            deliver(recipient,1,0);
            SetEvent(ready);
            REQUIRE(WaitForSingleObject(next,3000)==WAIT_OBJECT_0);
            deliver(recipient,1,0);
            bindMouse(nullptr);
            DestroyWindow(recipient);
        });
        REQUIRE(WaitForSingleObject(ready,3000)==WAIT_OBJECT_0);
        RncRawStep(game,0,0,1);
        REQUIRE(observer.listener && !running && registration(recipient)==Owner::Self);
        deliver(game,1,0);
        expect(0);
        SetEvent(next);
        REQUIRE(WaitForSingleObject(ready,3000)==WAIT_OBJECT_0);
        expect(1);
        RncRawStop();
        REQUIRE(!observer.listener && registration(recipient)==Owner::Self);
        expect(0);
        SetEvent(next);
        device.join();
        CloseHandle(ready);
        CloseHandle(next);
        // No producer, followed by a new device owner. Never unbind it.
        for(int i=0;i<200 && !worker.registered;++i) {
            RncRawStep(game,0,0,1);
            Sleep(1);
        }
        REQUIRE(running && worker.registered);
        bindMouse(other);
        RncRawStep(game,0,0,1);
        REQUIRE(observer.listener && !running && registration(other)==Owner::Self);
        deliver(other,1,0);
        expect(1);
        RncRawStop();
        REQUIRE(registration(other)==Owner::Self);
        bindMouse(nullptr);
        // Repeat via the SDL adapter with an actual hidden SDL window.
        SDL_SetMainReady();
        REQUIRE(SDL_Init(SDL_INIT_VIDEO)==0);
        auto sdl=SDL_CreateWindow("test",0,0,320,240,SDL_WINDOW_HIDDEN);
        REQUIRE(sdl);
        SDL_SysWMinfo info{};
        SDL_VERSION(&info.version);
        REQUIRE(SDL_GetWindowWMInfo(sdl,&info));
        HWND native=info.info.win.window;
        REQUIRE(!IsWindowVisible(native));
        REQUIRE(desktopName(GetThreadDesktop(GetWindowThreadProcessId(native,nullptr)))==desktopName(desk));
        fakeForeground=native;
        sdlFocus=sdl;
        bindMouse(native);
        RncRawStep(sdl,0,0);
        REQUIRE(observer.listener && !running && registration(native)==Owner::Self);
        deliver(native,1,0);
        expect(1);
        sdlFocus=nullptr;
        RncRawStep(sdl,0,0);
        REQUIRE(!observer.listener && registration(native)==Owner::Self);
        expect(0);
        REQUIRE(!IsWindowVisible(native));
        bindMouse(nullptr);
        SDL_DestroyWindow(sdl);
        SDL_Quit();
        DestroyWindow(other);
        DestroyWindow(game);
        isolated(desk);
    });
    ui.join();
    REQUIRE(CloseDesktop(desk));
    std::puts("PASS: HWND and SDL, foreground, peek/remove, owner thread change, private receiver handoff and teardown");
}
