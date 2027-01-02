"""Apply shared display policy only in disposable story sources."""
from pathlib import Path


def once(text, key, value):
    if text.count(key) != 1:
        raise ValueError(f"Unexpected display adapter input: {key}")
    return text.replace(key, value)


def direct(text, native):
    if native:
        return text
    # Create the SDL window at the final dimensions before Vulkan queries its surface.
    key = "if(mode->flags & VIDEOMODEEXCLUSIVE){\n\t\tw = SDL_CreateWindow"
    return '#include "Display.h"\n' + once(text, key, """if(RncDisplayDesktop()){
        SDL_Rect area;
        if(SDL_GetDisplayBounds(0, &area) != 0) return 0;
        SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
        w = SDL_CreateWindow(win.winTitle, area.x, area.y, area.w, area.h,
            SDL_WINDOW_BORDERLESS | SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
        if(w){
            RncDisplayAttach(w, 1);
            SDL_ShowWindow(w);
        }
    }else """ + key)


def classic(text, native):
    # Bypass saved mode selection without writing monitor dimensions into
    # the chapter's preferences. Never request an exclusive mode.
    desktop = """int width = GetSystemMetrics(SM_CXSCREEN), height = GetSystemMetrics(SM_CYSCREEN);
        RncDisplayAttach(PSGLOBAL(window), 0);""" if native else """SDL_DisplayMode desktop;
        if(SDL_GetDesktopDisplayMode(0, &desktop) != 0) return FALSE;
        int width = desktop.w, height = desktop.h;"""
    key = "FrontEndMenuManager.m_nPrefsSubsystem = GcurSel;\n#endif"
    text = once(text, key, key + """
    if(RncDisplayDesktop()){
        for(GcurSelVM = 0; GcurSelVM < RwEngineGetNumVideoModes(); ++GcurSelVM){
            RwEngineGetVideoModeInfo(&vm, GcurSelVM);
            if(!(vm.flags & rwVIDEOMODEEXCLUSIVE)) break;
        }
        if(GcurSelVM >= RwEngineGetNumVideoModes() || !RwEngineSetVideoMode(GcurSelVM))
            return FALSE;
        """ + desktop + """
        RsGlobal.width = RsGlobal.maximumWidth = width;
        RsGlobal.height = RsGlobal.maximumHeight = height;
        PSGLOBAL(fullScreen) = FALSE;
#ifndef PS2_MENU
        FrontEndMenuManager.m_nCurrOption = 0;
#endif
#ifdef MULTISAMPLING
        RwD3D8EngineSetMultiSamplingLevels(1 << FrontEndMenuManager.m_nPrefsMSAALevel);
#endif
        return TRUE;
    }""")
    if native:
        text = once(text, "if (CMenuManager::m_PrefsVsync)", "if (RncDisplaySync(CMenuManager::m_PrefsVsync))")
        text = once(text, "if (frameLimit == 0 ||", "if (RncDisplayLimit() >= 0 || frameLimit == 0 ||")
        text = once(text, "return CreateWindow(AppClassName, RsGlobal.appName,", """if(RncDisplayDesktop())
        return CreateWindowEx(WS_EX_APPWINDOW, AppClassName, RsGlobal.appName,
            WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, 0, 0, GetSystemMetrics(SM_CXSCREEN),
            GetSystemMetrics(SM_CYSCREEN), nil, nil, (HINSTANCE)instance, nil);
    return CreateWindow(AppClassName, RsGlobal.appName,""")
    else:
        tag = "psMouseSetPos(RwV2d *pos)\n{"
        text = once(text, tag, tag + """
    if (!WindowFocused || !PSGLOBAL(window) || SDL_GetKeyboardFocus()!=PSGLOBAL(window)) return;""")
        for value in ("m_PrefsVsync", "m_PrefsFrameLimiter"):
            arg = f"FrontEndMenuManager.{value} || FrontEndMenuManager.m_bMenuActive"
            text = once(text, "if (" + arg + ")", "if (RncDisplaySync(" + arg + "))")
        if "TimeForNextFrame()" in text:
            text = once(text, "if (TimeForNextFrame())", "if (RncDisplayLimit() >= 0 || TimeForNextFrame())")
        else:
            text = once(text, "if (!FrontEndMenuManager.m_PrefsFrameLimiter ||",
                        "if (RncDisplayLimit() >= 0 || !FrontEndMenuManager.m_PrefsFrameLimiter ||")
        for a,b in (("RESTORED","SHOWN"), ("MINIMIZED","HIDDEN")):
            key = "case SDL_WINDOWEVENT_" + b + ": windowIconifyCB"
            text = once(text, key, "case SDL_WINDOWEVENT_" + a + ":\n                " + key)
    return '#include "Display.h"\n' + text


def hosted(text, window):
    if window:
        key = "void PortWindowWarpMouse(int x, int y)\n{\n    if (!window)"
        text = once(text, key, key[:-1] + " || SDL_GetKeyboardFocus()!=window)")
        key = "SDL_Window *made = SDL_CreateWindow(title,"
        text = once(text, key, """if (RncDisplayDesktop() && !offscreen) {
        SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
        flags &= ~(SDL_WINDOW_RESIZABLE | SDL_WINDOW_FULLSCREEN_DESKTOP);
        flags |= SDL_WINDOW_BORDERLESS;
        if (SDL_GetDesktopDisplayMode(chosenDisplay, &desktop) == 0) {
            width = desktop.w;
            height = desktop.h;
        }
    }
    """ + key)
        text = once(text, "if (made && !fullScreen)", """if (made && !offscreen) RncDisplayAttach(made, 1);
    if (made && !fullScreen)""")
        text = once(text, 'bool fullScreen = mode.fullScreen', """if (RncDisplayDesktop()) {
        windowFullScreen = false;
        gameWidth = mode.width;
        gameHeight = mode.height;
        return;
    }
    bool fullScreen = mode.fullScreen""")
    else:
        text = once(text, "if (saved >= 0)\n        dialog->mode = saved;",
                    "if (saved >= 0 && !RncDisplayDesktop())\n        dialog->mode = saved;")
        text = once(text, "bool skip = (select &&", "bool skip = (RncDisplayDesktop() && !rendererCrashed && !crashReported) || (select &&")
        text = once(text, "bool vsync = forced || GetVerticalSync();",
                    "bool vsync = forced || RncDisplaySync(GetVerticalSync());")
        text = once(text, "    WaitForFrameLimit();", "    if (RncDisplayLimit() < 0) WaitForFrameLimit();")
        text = once(text, "    int32 limit = GetFrameLimit();\n    int refresh = PortWindowRefreshRate();\n    if (refresh <= 0)\n        refresh = 60;\n    RwUInt32 flags",
                    """    int32 limit = RncDisplayLimit() >= 0 ? RncDisplayLimit() : GetFrameLimit();
    int refresh = PortWindowRefreshRate();
    if (refresh <= 0)
        refresh = 60;
    RwUInt32 flags""")
    return '#include "Display.h"\n' + text


def patch(key, root):
    if key == "sa":
        return
    native = key == "iii"
    path = root / "src/skel" / ("win/win.cpp" if native else "sdl2/sdl2.cpp")
    path.write_bytes(classic(path.read_text(encoding="latin1"), native).encode("latin1"))


def platform(source: Path, scratch: Path):
    result = {}
    for filename in ("window_sdl2.cpp", "osw_linux.cpp"):
        path = source / "port/linux/platform" / filename
        dest = scratch / path.relative_to(source)
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(hosted(path.read_text(encoding="latin1"), filename.startswith("window")).encode("latin1"))
        result[path] = dest
    return result
