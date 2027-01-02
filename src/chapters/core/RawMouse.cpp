#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <SDL_video.h>
#include <SDL_keyboard.h>
#include <SDL_syswm.h>
#include "RawMouse.h"
#include "RawMouseState.h"

namespace {
using namespace rnc::raw;

Owner registration(HWND receiver) {
    RAWINPUTDEVICE devices[32]{};
    UINT count=ARRAYSIZE(devices);
    const UINT used=GetRegisteredRawInputDevices(devices,&count,sizeof(RAWINPUTDEVICE));
    if (used==UINT(-1) || used>ARRAYSIZE(devices)) return Owner::Unknown;
    return owner(devices,used,receiver);
}

struct Worker {
    // All but motion are written before the thread starts or after it joins.
    // The window handle is published through the startup event.
    HWND target{}, receiver{};
    HANDLE stop{}, started{}, thread{};
    Motion motion;
    // Scale and registration are owned solely by the game thread.
    Scale scale;
    bool registered{};

    bool foreground() const {
        return target && GetForegroundWindow()==target && !IsIconic(target);
    }

    static LRESULT CALLBACK route(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
        if (msg==WM_NCCREATE) {
            auto* create=reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        } else if (msg==WM_INPUT && GET_RAWINPUT_CODE_WPARAM(wp)==RIM_INPUT) {
            auto* self=reinterpret_cast<Worker*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
            if (self && self->foreground()) {
                RAWINPUT raw{};
                UINT size=sizeof(raw);
                const UINT got=GetRawInputData(reinterpret_cast<HRAWINPUT>(lp),RID_INPUT,&raw,&size,sizeof(RAWINPUTHEADER));
                if (got!=UINT(-1) && got>=sizeof(RAWINPUTHEADER)+sizeof(RAWMOUSE) &&
                    raw.header.dwType==RIM_TYPEMOUSE && raw.header.wParam==RIM_INPUT) {
                    const auto& m=raw.data.mouse;
                    self->motion.packet(DWORD(GetMessageTime()),true,!(m.usFlags&MOUSE_MOVE_ABSOLUTE),
                                        {m.lLastX,m.lLastY});
                }
            }
        }
        // Foreground WM_INPUT requires default processing even on failure.
        return DefWindowProcW(hwnd,msg,wp,lp);
    }

    static DWORD WINAPI run(void* context) {
        auto& self=*static_cast<Worker*>(context);
        WNDCLASSW cls{};
        cls.lpfnWndProc=route;
        cls.lpszClassName=L"RncMotionReceiver";
        cls.hInstance=GetModuleHandleW(nullptr);
        const auto atom=RegisterClassW(&cls);
        if (atom)
            self.receiver=CreateWindowExW(0,cls.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,
                                          nullptr,cls.hInstance,&self);
        SetEvent(self.started);
        if (self.receiver) {
            while (MsgWaitForMultipleObjectsEx(1,&self.stop,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE)==WAIT_OBJECT_0+1) {
                MSG msg{};
                while (WaitForSingleObject(self.stop,0)==WAIT_TIMEOUT &&
                       PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))
                    DispatchMessageW(&msg);
            }
            DestroyWindow(self.receiver);
        }
        if (atom) UnregisterClassW(cls.lpszClassName,cls.hInstance);
        return 0;
    }

    bool begin(HWND window) {
        target=window;
        if (!foreground() || registration(nullptr)!=Owner::Free) return false;
        started=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        stop=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if (!started || !stop) return false;
        thread=CreateThread(nullptr,0,run,this,0,nullptr);
        return thread!=nullptr;
    }

    bool activate() {
        // Never block a returning game window on worker initialization.
        if (WaitForSingleObject(started,0)==WAIT_TIMEOUT) return true;
        if (!receiver) return false;
        // Only the game thread registers. SDL can already own this usage in
        // relative mode. Leave its registration and all legacy events intact.
        if (!foreground() || registration(nullptr)!=Owner::Free) return false;
        RAWINPUTDEVICE mouse{1,2,0,receiver};
        if (!RegisterRawInputDevices(&mouse,1,sizeof(mouse))) return false;
        motion.read(GetTickCount());
        registered=true;
        return true;
    }

    void close() {
        if (thread) {
            if (registered && receiver && registration(receiver)==Owner::Self) {
                RAWINPUTDEVICE mouse{1,2,RIDEV_REMOVE,nullptr};
                RegisterRawInputDevices(&mouse,1,sizeof(mouse));
            }
            SetEvent(stop);
            WaitForSingleObject(thread,INFINITE);
            CloseHandle(thread);
        }
        if (stop) CloseHandle(stop);
        if (started) CloseHandle(started);
        thread=stop=started=nullptr;
        target=receiver=nullptr;
        motion.read(GetTickCount());
        scale={};
        registered=false;
    }
};

Worker worker;
void* session;
bool running;
}

void RncRawStop() {
    if (!session) return;
    worker.close();
    session=nullptr;
    running=false;
}

void RncRawStep(void* handle,int x,int y) {
    auto* window=static_cast<SDL_Window*>(handle);
    if (!window || SDL_GetKeyboardFocus()!=window) {
        RncRawStop();
        return;
    }
    if (session!=handle) {
        RncRawStop();
        session=handle;
        SDL_SysWMinfo info{};
        SDL_VERSION(&info.version);
        if (!SDL_GetWindowWMInfo(window,&info) || info.subsystem!=SDL_SYSWM_WINDOWS) return;
        running=worker.begin(info.info.win.window);
        if (!running) worker.close();
        return;
    }
    if (!running) return;
    if (!worker.foreground() || WaitForSingleObject(worker.thread,0)!=WAIT_TIMEOUT ||
        (worker.registered ? registration(worker.receiver)!=Owner::Self : !worker.activate())) {
        worker.close();
        running=false; // Never compete with a subsequent registration.
        return;
    }
    if (worker.registered) worker.scale.step({x,y},worker.motion.read(GetTickCount()));
}

void RncRawPreview(float* x,float* y) {
    if (running && worker.registered && x && y && worker.foreground())
        worker.scale.choose(worker.motion.preview(),*x,*y);
}
