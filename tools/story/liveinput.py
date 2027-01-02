"""Read the current pointer between steps without taking the next pad sample."""
from pathlib import Path
import re


def once(text, key, value):
    if text.count(key) != 1:
        raise ValueError(f"Unexpected camera input contract: {key}")
    return text.replace(key, value)


def adapt(path, fn):
    source = path.read_text(encoding="latin1")
    body = fn(source)
    path.write_bytes(body.encode("latin1"))


def platform(scratch):
    def events(t):
        t = once(t, "case SDL_MOUSEMOTION: {", """case SDL_MOUSEMOTION: {
            if (relativeMouse && window && SDL_GetKeyboardFocus() == window &&
                sdl.motion.windowID == SDL_GetWindowID(window) && sdl.motion.which != SDL_TOUCH_MOUSEID)
                rnc::live::mouse().motion(float(sdl.motion.xrel), float(sdl.motion.yrel));""")
        t = once(t, "event->type = PORT_EVENT_FOCUS;", """RncRawStop();
                rnc::live::mouse().reset();
                event->type = PORT_EVENT_FOCUS;""")
        t = once(t, "event->type = PORT_EVENT_MINIMISED;", """RncRawStop();
                rnc::live::mouse().reset();
                event->type = PORT_EVENT_MINIMISED;""")
        t = once(t, "relativeMouse = relative;", """RncRawStop();
    rnc::live::mouse().reset();
    relativeMouse = relative;""")
        t = once(t, "Uint32 buttons = SDL_GetRelativeMouseState", """rnc::live::mouse().read();
    Uint32 buttons = SDL_GetRelativeMouseState""")
        tag = "Uint32 buttons = SDL_GetRelativeMouseState(&state->dx, &state->dy);"
        t = once(t, tag, tag + """
    if (relativeMouse && relativeForPlay)
        RncRawStep(window, state->dx, state->dy);
    else
        RncRawStop();""")
        tag = "void PortWindowDestroy()\n{"
        t = once(t, tag, tag + "\n    RncRawStop();")
        return '#include "LiveInput.h"\n#include "RawMouse.h"\n' + t

    adapt(scratch / "port/linux/platform/window_sdl2.cpp", events)


def follow(t, sa):
    # Derive the lens-scaled gains from the exact selected camera path. Keep
    # tuning and sensitivity owned by the original camera and user settings.
    if sa:
        start = t.index("void CCam::Process_FollowPed_SA(")
        body = t[start:t.index("\n}", start)]
        gains = []
        for field, axis in (("Beta", "x"), ("Alpha", "y")):
            var = "pPad->GetAmountMouseMoved()." + axis
            value, = re.findall(r"Stick" + field + r"Offset = (\(" + re.escape(var) + r"[^;]*);", body)
            gains.append(value.replace(var, "1.0f"))
        tag = "        StickBetaOffset = (pPad->GetAmountMouseMoved().x"
        patch = """        if (&TheCamera.Cams[TheCamera.ActiveCam] == this)
            rnc::live::mouse().follow(this, rnc::live::pairOf(float(%s), float(%s)),
                rnc::live::pairOf(pPad->GetAmountMouseMoved().x, pPad->GetAmountMouseMoved().y));
""" % tuple(gains)
    else:
        start = t.index("CCam::Process_FollowPedWithMouse(")
        body = t[start:t.index("\n}", start)]
        gains = []
        for offset, stick, axis in (("Beta", "LookLeftRight", "X"), ("Alpha", "LookUpDown", "Y")):
            scale, = re.findall(stick + r" = ([^;\n]+)\*Mouse" + axis + ";", body)
            gain, = re.findall(offset + r"Offset = (" + stick + r" \* TheCamera\.[^;\n]+);", body)
            gains.append(gain.replace(stick, "(" + scale + ")"))
        tag = "\t\tfloat LookLeftRight, LookUpDown;"
        patch = """        if (&TheCamera.Cams[TheCamera.ActiveCam] == this && !CPad::GetPad(0)->ArePlayerControlsDisabled())
            rnc::live::mouse().follow(this, {float(%s), float(%s)}, {MouseX, MouseY});
""" % tuple(gains)
    return '#include "LiveInput.h"\n' + once(t, body, once(body, tag, patch + tag))


def vehicle(t, sa):
    start = t.index("CCam::Process_FollowCar_SA(")
    body = t[start:t.index("\n}", start)]
    gains = []
    for axis, offset, speed in (("x", "Beta", "betaSpeedFromStickX"), ("y", "Alpha", "alphaSpeedFromStickY")):
        if sa:
            var = "pPad->GetAmountMouseMoved()." + axis
            stick = "fStick" + axis.upper()
            movement = "Stick" + offset + "Offset"
            final, = re.findall(movement + r" \*= (CARCAM_SET[^;\n]+);", body)
        else:
            var = "pad->GetMouse" + axis.upper() + "()"
            stick = "mouse" + axis.upper()
            movement = axis + "Movement"
            final, = re.findall("float " + speed + " = " + movement + r" \* (CARCAM_SET[^;\n]+);", body)
        scale, = re.findall("float " + stick + " = " + re.escape(var) + r" \* ([^;\n]+);", body)
        lens, = re.findall(movement + " = " + stick + r" (\* [^;\n]*MouseAccelHorzntl);", body)
        gains.append("(" + scale + ") " + lens + " * " + final)
    if sa:
        tag = "        static float fMouseLookTimer;"
        patch = """
        if (&TheCamera.Cams[TheCamera.ActiveCam] == this && !TheCamera.m_bJustCameOutOfGarage &&
            (!bMouseSteering || pPad->GetVehicleMouseLook()))
            rnc::live::mouse().follow(this, rnc::live::pairOf(float(%s), float(%s)),
                rnc::live::pairOf(pPad->GetAmountMouseMoved().x, pPad->GetAmountMouseMoved().y));""" % tuple(gains)
    else:
        tag, = re.findall(r"float mouseX = pad->GetMouseX\(\) \* [^;\n]+;", body)
        patch = """
        if (&TheCamera.Cams[TheCamera.ActiveCam] == this && !TheCamera.m_bJustCameOutOfGarage &&
            CVehicle::m_bDisableMouseSteering && !correctAlpha)
            rnc::live::mouse().follow(this, {float(%s), float(%s)}, {pad->GetMouseX(), pad->GetMouseY()});""" % tuple(gains)
    return once(t, body, once(body, tag, tag + patch))


def classic_pad(t):
    # The native Clear() resets buttons only, leaving both movement axes live.
    tag = "void CPad::ClearMouseHistory()\n{"
    t = once(t, tag, tag + """
    PCTempMouseControllerState.x = NewMouseControllerState.x = OldMouseControllerState.x = 0;
    PCTempMouseControllerState.y = NewMouseControllerState.y = OldMouseControllerState.y = 0;""")
    tag = "void CPad::UpdateMouse()\n{"
    t = once(t, tag, """rnc::live::Pair RncPendingMotion()
{
    int x, y;
    SDL_GetMouseState(&x,&y); // Does not consume relative movement or clicks.
    if (!IsForegroundApp() || SDL_GetKeyboardFocus() != PSGLOBAL(window) ||
        !PSGLOBAL(cursorIsInWindow) || !x) return {};
    float dx = float(x-PSGLOBAL(lastMousePos.x)), dy = float(y-PSGLOBAL(lastMousePos.y));
    RncRawPreview(&dx, &dy);
    return {MousePointerStateHelper.bInvertHorizontally ? -dx : dx,
            MousePointerStateHelper.bInvertVertically ? -dy : dy};
}

""" + tag + """
    const bool observeMotion = rnc::live::mouse().owner && !FrontEndMenuManager.m_bMenuActive;
    rnc::live::mouse().reset();
    if (!IsForegroundApp() || !PSGLOBAL(window) || !PSGLOBAL(cursorIsInWindow) ||
        SDL_GetKeyboardFocus() != PSGLOBAL(window)) {
        RncRawStop();
        ClearMouseHistory();
        return;
    }
    if (!observeMotion) RncRawStop();""")
    tag = "int mouseState = SDL_GetMouseState(&xpos, &ypos);"
    t = once(t, tag, tag + """
        if (!xpos) {
            RncRawStop();
            ClearMouseHistory();
            return;
        }
        rnc::live::mouse().read();
        if (observeMotion)
            RncRawStep(PSGLOBAL(window), xpos - PSGLOBAL(lastMousePos.x), ypos - PSGLOBAL(lastMousePos.y));""")
    return '#include "LiveInput.h"\n#include "RawMouse.h"\n' + t


def classic_window(t):
    end = "RsEventHandler(rsRWTERMINATE, nil);"
    if t.count(end) != 2:
        raise ValueError("Unexpected in-game display teardown")
    t = t.replace(end, "RncRawStop();\n    " + end)
    tag = "WindowFocused = !!focused;"
    t = once(t, tag, tag + """
    rnc::live::mouse().reset();
    RncRawStop();
    if (focused && PSGLOBAL(window)) {
        int x, y;
        SDL_GetMouseState(&x, &y);
        PSGLOBAL(lastMousePos.x) = x;
        PSGLOBAL(lastMousePos.y) = y;
    }""")
    tag = "WindowIconified = !!iconified;"
    t = once(t, tag, tag + "\n    if (iconified) { RncRawStop(); rnc::live::mouse().reset(); }")
    return '#include "LiveInput.h"\n#include "RawMouse.h"\n' + t


def classic(t):
    t = once(t, "return !FrontEndMenuManager.m_PrefsFrameLimiter && !FrontEndMenuManager.m_bMenuActive",
             "return (RncDisplayLimit() >= 0 || !FrontEndMenuManager.m_PrefsFrameLimiter) && !FrontEndMenuManager.m_bMenuActive")
    tag = "gameplay.capture(RwCameraGetFrame(Scene.camera), TheCamera.Get_Just_Switched_Status());"
    t = once(t, tag, tag + """
            if (cut || TheCamera.Get_Just_Switched_Status()) rnc::live::mouse().reset();""")
    tag, = re.findall(r"FixedGameplay::RenderScope \w+\(gameplay\);", t)
    t = once(t, tag, tag + """
    // RenderScope saves and restores the tick matrix, even on an early return.
    if (gameplay.active() && !gameplay.stalled() && !CCutsceneMgr::IsCutsceneProcessing() &&
        !TheCamera.Get_Just_Switched_Status() && !CPad::GetPad(0)->ArePlayerControlsDisabled() &&
        CCamera::m_bUseMouse3rdPerson && CDraw::FadeValue == 0) {
        auto& current = TheCamera.Cams[TheCamera.ActiveCam];
        if (rnc::live::mouse().owner == &current) {
            extern rnc::live::Pair RncPendingMotion();
            auto turn = rnc::live::mouse().correction(&current, gameplay.renderAlpha(), RncPendingMotion());
            auto* frame = RwCameraGetFrame(Scene.camera);
            auto& m = *RwFrameGetMatrix(frame);
            if (rnc::live::orbit(m.right, m.at, m.up, m.pos, current.m_cvecTargetCoorsForFudgeInter,
                                 current.Source, RwCameraGetNearClipPlane(Scene.camera), turn)) {
                RwMatrixUpdate(&m);
                RwFrameUpdateObjects(frame);
            }
        }
    }""")
    return '#include "Display.h"\n#include "LiveInput.h"\n' + t


def sa_pad(t):
    tag = "void CPad::UpdateMouse()\n{"
    t = once(t, tag, tag + """
    rnc::live::mouse().reset();""")
    tag = "PCTempMouseControllerState.m_fWheelMoved = state.lZ;"
    t = once(t, tag, """if (MouseSmoothingSetting() > 0.0 || FrontEndMenuManager.m_field5c)
        rnc::live::mouse().reset();
    """ + tag)
    return '#include "LiveInput.h"\n' + t


def hosted(t):
    t = once(t, "const int32 limit = GetFrameLimit();",
             "const int32 limit = RncDisplayLimit() >= 0 ? RncDisplayLimit() : GetFrameLimit();")
    t = once(t, "gViewFrom = bCut ? view : gViewTo;", """if (bCut || TheCamera.m_bJust_Switched) rnc::live::mouse().reset();
    gViewFrom = bCut ? view : gViewTo;""")
    tag = "    SetView(view);"
    t = once(t, tag, """    // CPicture restores gViewTo after presentation. No gameplay state is predicted.
    const CCam& active = TheCamera.Cams[TheCamera.ActiveCam];
    if (rnc::live::mouse().owner == &active && !CCutsceneMgr::IsCutsceneRunning() &&
        !TheCamera.m_bJust_Switched && !CPad::GetPad(0)->DisablePlayerControls &&
        CCamera::m_bUseMouse3rdPerson && CDraw::FadeValue == 0 && Scene.camera) {
        const rnc::live::Input& mouse = rnc::live::mouse();
        rnc::live::Pair unread = mouse.pending;
        RncRawPreview(&unread.x, &unread.y);
        if (MousePointerStateHelper.GetLeftAndRightInverted()) unread.x = -unread.x;
        if (MousePointerStateHelper.GetUpAndDownInverted()) unread.y = -unread.y;
        Place& v = view.place;
        rnc::live::orbit(v.axis[0], v.axis[1], v.axis[2], v.pos, active.m_cvecTargetCoorsForFudgeInter,
                         active.Source, RwCameraGetNearClipPlane(Scene.camera),
                         mouse.correction(&active, gAlpha, unread));
    }
""" + tag)
    return once(t, '#include "Camera.h"', '''#include "Camera.h"
#include "LiveInput.h"
#include "RawMouse.h"
#include "Display.h"
#include "Pad.h"
#include "../RwStuff/setup.h"''')


def direct_input(t):
    # DirectInput already supplies the current delta every picture. Never
    # claim another mouse registration or drain the pad for a second read.
    # An Alt+Tab can leave devices unacquirable until another window message.
    for device in ("PSGLOBAL(mouse)", "(*pPad)"):
        call = "hr = " + device + "->Acquire();"
        pattern = re.escape(call) + r"\n[ \t]+while\( hr == DIERR_INPUTLOST \)[ \t]*\n[ \t]+" + re.escape(call)
        replacement = "if (!IsForegroundApp()) return DIERR_INPUTLOST;\n        " + call
        if device == "PSGLOBAL(mouse)":
            replacement += "\n        if (FAILED(hr)) return hr;"
        t, count = re.subn(pattern, replacement, t)
        if count != 1:
            raise ValueError(f"Unexpected DirectInput acquisition path for {device}")
    return once(t, "// If input is lost then acquire and keep trying", "// Retry on the next focused picture.")


def native(t):
    # This chapter already reads DirectInput and advances the camera on each
    # picture. Discard its old picture delta on a camera or focus reset too.
    for tag in ("void CPad::ClearMouseHistory()\n{", "void CPad::Clear(bool bResetPlayerControls)\n{"):
        t = once(t, tag, tag + "\n    MouseXThisFrame = MouseYThisFrame = 0.0f;")
    return t


def patch(key: str, root: Path):
    src = root / "src"
    if key == "iii":
        adapt(src / "core/Pad.cpp", native)
        adapt(src / "skel/win/win.cpp", direct_input)
    elif key == "sa":
        folder = src / "Game/Core"
        adapt(folder / "FrameSteps.cpp", hosted)
        adapt(folder / "Pad.cpp", sa_pad)
        adapt(folder / "Camera.cpp", lambda t: vehicle(follow(t, True), True))
    else:
        adapt(src / "skel/sdl2/sdl2.cpp", classic_window)
        adapt(src / "core/Pad.cpp", classic_pad)
        adapt(src / "core/Cam.cpp", lambda t: vehicle(follow(t, False), False))
        adapt(src / "core/main.cpp", classic)
