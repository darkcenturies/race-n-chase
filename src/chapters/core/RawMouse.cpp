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

Owner registration(HWND receiver, HWND game=nullptr, HWND* recipient=nullptr) {
    RAWINPUTDEVICE devices[32]{};
    UINT count=ARRAYSIZE(devices);
    const UINT used=GetRegisteredRawInputDevices(devices,&count,sizeof(RAWINPUTDEVICE));
    if (used==UINT(-1) || used>ARRAYSIZE(devices)) return Owner::Unknown;
    if (recipient) {
        *recipient=nullptr;
        for (UINT i=0;i<used;++i) {
            const auto& d=devices[i];
            if (d.usUsagePage==1 && d.usUsage==2 && !(d.dwFlags&RIDEV_REMOVE))
                *recipient=d.hwndTarget ? d.hwndTarget : game;
        }
    }
    return owner(devices,used,receiver);
}

// Only relative mouse motion for the focused game. No clicks, wheel,
// keyboard or other HID payload enters the camera accumulator.
void observe(Motion& motion, LPARAM lp, DWORD stamp) {
    RAWINPUT raw{};
    UINT size=sizeof(raw);
    const UINT got=GetRawInputData(reinterpret_cast<HRAWINPUT>(lp),RID_INPUT,&raw,&size,sizeof(RAWINPUTHEADER));
    if (got==UINT(-1) || got<sizeof(RAWINPUTHEADER)+sizeof(RAWMOUSE) ||
        raw.header.dwType!=RIM_TYPEMOUSE || raw.header.dwSize>got ||
        raw.header.dwSize<sizeof(RAWINPUTHEADER)+sizeof(RAWMOUSE)) return;
    const auto& m=raw.data.mouse;
    motion.packet(stamp,true,!(m.usFlags&MOUSE_MOVE_ABSOLUTE),{m.lLastX,m.lLastY});
}

bool focused(HWND window) {
    return window && GetForegroundWindow()==window && !IsIconic(window);
}

// A registered mouse can target SDL, the game itself or an input library's
// private message window. Read its WM_INPUT on that exact in-process thread,
// once on removal. Do not divert messages or modify another owner's device.
struct Observer {
    std::mutex gate;
    HWND game{}, destination{};
    DWORD thread{};
    HHOOK listener{};
    Motion motion;
    Scale scale;

    static LRESULT CALLBACK receive(int code,WPARAM wp,LPARAM lp);

    void message(const MSG& msg) {
        if (msg.message!=WM_INPUT) return;
        const DWORD saved=GetLastError();
        {
            const std::lock_guard lock(gate);
            if (destination && msg.hwnd==destination && GetCurrentThreadId()==thread && focused(game))
                observe(motion,msg.lParam,msg.time);
        }
        SetLastError(saved);
    }

    void close() {
        if (!listener) return;
        // A callback on an input thread may still be unwinding on detach.
        {
            const std::lock_guard lock(gate);
            destination=game=nullptr;
            thread=0;
        }
        UnhookWindowsHookEx(listener);
        listener=nullptr;
        motion.read(GetTickCount());
        scale={};
    }

    void step(HWND window,HWND recipient,Delta pad) {
        DWORD pid=0;
        const DWORD tid=GetWindowThreadProcessId(recipient,&pid);
        if (!tid || pid!=GetCurrentProcessId()) { close(); return; }
        if (listener && game==window && destination==recipient && thread==tid) {
            scale.step(pad,motion.read(GetTickCount()));
            return;
        }
        close();
        // Never install a desktop-wide listener, even if a target closes.
        listener=SetWindowsHookExW(WH_GETMESSAGE,receive,nullptr,tid);
        if (!listener) return;
        const std::lock_guard lock(gate);
        motion.read(GetTickCount());
        game=window;
        destination=recipient;
        thread=tid;
    }
};

Observer observer;
LRESULT CALLBACK Observer::receive(int code,WPARAM wp,LPARAM lp) {
    if (code==HC_ACTION && wp==PM_REMOVE && lp)
        observer.message(*reinterpret_cast<const MSG*>(lp));
    return CallNextHookEx(nullptr,code,wp,lp);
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
                observe(self->motion,lp,DWORD(GetMessageTime()));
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
HWND session;
bool running;
bool tried;
}

void RncRawStop() {
    observer.close();
    if (running) worker.close();
    session=nullptr;
    running=tried=false;
}

void RncRawStep(void* handle,int x,int y,int nativeWindow) {
    HWND window=nullptr;
    if (nativeWindow) window=static_cast<HWND>(handle);
    else if (handle && SDL_GetKeyboardFocus()==handle) {
        SDL_SysWMinfo info{};
        SDL_VERSION(&info.version);
        if (SDL_GetWindowWMInfo(static_cast<SDL_Window*>(handle),&info) &&
            info.subsystem==SDL_SYSWM_WINDOWS) window=info.info.win.window;
    }
    if (!focused(window)) { RncRawStop(); return; }
    if (session!=window) {
        RncRawStop();
        session=window;
    }
    HWND recipient=nullptr;
    const Owner state=registration(running && worker.registered ? worker.receiver : nullptr,
                                   window,&recipient);
    if (state==Owner::Other || state==Owner::Unknown) {
        if (running) { worker.close(); running=false; }
        if (recipient) observer.step(window,recipient,{x,y});
        else observer.close();
        tried=false;
        return;
    }
    observer.close();
    // With no raw input producer (e.g. legacy cursor input), retain the
    // foreground-only receiver until another owner takes the usage.
    if (!running) {
        if (tried || state!=Owner::Free) return;
        tried=true;
        running=worker.begin(window);
        if (!running) worker.close();
        return;
    }
    if (WaitForSingleObject(worker.thread,0)!=WAIT_TIMEOUT ||
        (worker.registered ? state!=Owner::Self : !worker.activate())) {
        worker.close();
        running=false;
        return;
    }
    if (worker.registered) worker.scale.step({x,y},worker.motion.read(GetTickCount()));
}

void RncRawPreview(float* x,float* y) {
    if (!x || !y || !focused(session)) return;
    if (observer.listener) observer.scale.choose(observer.motion.preview(),*x,*y);
    else if (running && worker.registered) worker.scale.choose(worker.motion.preview(),*x,*y);
}
