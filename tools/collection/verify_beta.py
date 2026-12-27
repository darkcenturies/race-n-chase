"""Opt-in native D3D9 smoke test on an invisible, non-activating window."""

from pathlib import Path
import shutil

from .prepare_re3 import replace_once


def player_runtime(engine: Path):
    """Keep normal profile paths and window handling independent of the test harness."""
    root = engine / "src"
    win = root / "skel/win/win.cpp"
    code = win.read_text(encoding="latin-1")
    begin = code.index("\tSystemParametersInfo(SPI_SETSCREENSAVEACTIVE, FALSE")
    end = code.index("\tUpdateWindow(PSGLOBAL(window));", begin)
    code = code[:begin] + "\tShowWindow(PSGLOBAL(window), cmdShow);\n" + code[end:]
    begin = code.index("\tShowCursor(TRUE);")
    end = code.index("\tSetErrorMode(0);", begin)
    code = code[:begin] + "\tShowCursor(TRUE);\n" + code[end:]
    code = replace_once(code, "\tSystemParametersInfo(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, nil, SPIF_SENDCHANGE);", "")
    mouse = "HRESULT _InputInitialiseMouse()\n{"
    code = replace_once(code, mouse, mouse + "\n\tif (!PSGLOBAL(dinterface)) return E_FAIL;")
    win.write_bytes(code.encode("latin-1"))
    for name, old, new in (
        ("ModHost", 'std::filesystem::path(executable).parent_path()/"modloader/required.vals"',
         'std::filesystem::current_path()/"modloader/required.vals"'),
        ("MenuHost", "std::filesystem::path(path).parent_path()", "std::filesystem::current_path()"),
        ("GraphicsBackend", "const bool vulkan=_wcsicmp(",
         "constexpr bool testVulkan=false;\n    const bool vulkan=_wcsicmp("),
    ):
        target = root / "extras" / (name + ".cpp")
        target.write_bytes(replace_once(target.read_text(encoding="latin-1"), old, new).encode("latin-1"))


def add_verification(engine: Path):
    root = engine / "src"

    def change(file, pairs):
        target = root / file
        text = target.read_text(encoding="latin-1")
        for before, after in pairs:
            text = replace_once(text, before, after)
        target.write_bytes(("extern bool CollectionVerifying();\n" + text).encode("latin-1"))

    # Do not toggle Windows accessibility, focus and power settings for a game.
    # These broadcasts also wait on unrelated desktop windows during startup.
    win = root / "skel/win/win.cpp"
    code = win.read_text(encoding="latin-1")
    begin = code.index("\tSystemParametersInfo(SPI_SETSCREENSAVEACTIVE, FALSE")
    end = code.index("\tUpdateWindow(PSGLOBAL(window));", begin) + len("\tUpdateWindow(PSGLOBAL(window));")
    code = code[:begin] + """\tif (!CollectionVerifying()) {
        ShowWindow(PSGLOBAL(window), cmdShow);
        UpdateWindow(PSGLOBAL(window));
    }""" + code[end:]
    begin = code.index("\tShowCursor(TRUE);")
    end = code.index("\tSetErrorMode(0);", begin)
    code = code[:begin] + """\tif (!CollectionVerifying()) ShowCursor(TRUE);
    else {
        extern bool BetaVerified();
        return BetaVerified() ? 0 : 2;
    }
""" + code[end:]
    code = replace_once(code, "\tSystemParametersInfo(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, nil, SPIF_SENDCHANGE);", "")
    code = replace_once(code, "return CreateWindow(AppClassName,", """if (CollectionVerifying())
        return CreateWindowEx(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, AppClassName, RsGlobal.appName,
            WS_POPUP, -32000, -32000, BetaVerificationHeight()*16/9, BetaVerificationHeight(), nil, nil, (HINSTANCE)instance, nil);
    return CreateWindow(AppClassName,""")
    code = replace_once(code, "if (FrontEndMenuManager.m_nPrefsWindowed)\n\t\tGcurSelVM = bestWndMode;",
        """if (CollectionVerifying()) {
        if (bestWndMode < 0) return FALSE;
        FrontEndMenuManager.m_nPrefsWindowed = 1;
        vm.height = BetaVerificationHeight();
        vm.width = vm.height * 16 / 9;
    }
    if (FrontEndMenuManager.m_nPrefsWindowed)
        GcurSelVM = bestWndMode;""")
    begin = code.index("\t\tRECT rect;", code.index("\t\tPSGLOBAL(fullScreen) = TRUE;", code.index("GcurSelVM = bestWndMode;")))
    begin = code.index("\n", begin) + 1
    end = code.index("\t\t// Have to get actual size", begin)
    code = code[:begin] + "\t\tif (!CollectionVerifying()) {\n" + code[begin:end] + "\t\t}\n" + code[end:]
    code = code.replace("MessageBoxW(nil,", "if (!CollectionVerifying()) MessageBoxW(nil,")
    code = code.replace("MessageBox(nil,", "if (!CollectionVerifying()) MessageBox(nil,")
    code = code.replace("ShowCursor(FALSE);", "if (CollectionVerifying()) return 0;\n\t\t\tShowCursor(FALSE);")
    code = code.replace("SetWindowPos(window, HWND_TOP,", "if (!CollectionVerifying()) SetWindowPos(window, HWND_TOP,")
    code = code.replace("SetErrorMode(SEM_FAILCRITICALERRORS);", "if (!CollectionVerifying()) SetErrorMode(SEM_FAILCRITICALERRORS);")
    code = code.replace("Re3TrainerClipCursor(nil);", "if (!CollectionVerifying()) Re3TrainerClipCursor(nil);")
    code = code.replace("\tClipCursor(nil);", "\tif (!CollectionVerifying()) ClipCursor(nil);")
    code = replace_once(code, 'HRESULT _InputInitialiseMouse()\n{', 'HRESULT _InputInitialiseMouse()\n{\n\tif (CollectionVerifying() || !PSGLOBAL(dinterface)) return E_FAIL;')
    code = replace_once(code, "if ( _InputInitialise() == S_OK )", "if (!CollectionVerifying() && _InputInitialise() == S_OK)")
    # Observe the real startup path. Forcing a skip here would hide regressions.
    direct = "gGameState = CollectionFeatures::IiiDemo() ? GS_INIT_ONCE : GS_START_UP;"
    code = replace_once(code, direct, direct + """
    if (CollectionVerifying() && gGameState == GS_INIT_ONCE) {
        if (FILE* f = fopen("verify-movies.txt", "w")) {
            fprintf(f, "pid=%lu direct=1 bypass=1\\n", GetCurrentProcessId());
            fclose(f);
        }
    }""")
    code = replace_once(code, "CIntroMovie::RunState();", """if (CollectionVerifying() &&
                            (gGameState == GS_INIT_LOGO_MPEG || gGameState == GS_INIT_INTRO_MPEG)) {
                            if (FILE* f = fopen("verify-movies.txt", "a")) {
                                fprintf(f, "movie=%s\\n", gGameState == GS_INIT_LOGO_MPEG ? "logo" : "titles");
                                fclose(f);
                            }
                        }
                        CIntroMovie::RunState();""")
    code = replace_once(code, "switch ( gGameState )", """if (CollectionVerifying() && IsWindowVisible(PSGLOBAL(window))) return 3;
                switch ( gGameState )""")
    code = replace_once(code, '#include "common.h"', """#include "common.h"
static int BetaVerificationHeight()
{
    const char* height = getenv("BETA_VERIFY_HEIGHT");
    if (height && !strcmp(height,"1080")) return 1080;
    if (height && !strcmp(height,"720")) return 720;
    return 540;
}

""")
    win.write_bytes(("extern bool CollectionVerifying();\n" + code).encode("latin-1"))

    change("core/Frontend.cpp", [("SetCursorPos(Point.x, Point.y);", "if (!CollectionVerifying()) SetCursorPos(Point.x, Point.y);")])
    change("core/Pad.cpp", [("void CPad::UpdatePads(void)\n{", """void CPad::UpdatePads(void)
{
    if (CollectionVerifying()) {
        extern bool BetaWalk();
        extern bool BetaSkipIntro();
        GetPad(0)->OldState = GetPad(0)->NewState;
        GetPad(0)->NewState.Clear();
        GetPad(1)->NewState.Clear();
        if (BetaWalk()) GetPad(0)->NewState.LeftStickY = -128;
        extern bool VerifyPhotoForward();
        if (VerifyPhotoForward()) {
            IsAffectedByController = false;
            NewKeyState.VK_KEYS['W'] = 1;
        }
        if (BetaSkipIntro()) GetPad(0)->NewState.Cross = 255;
        return;
    }""")])
    change("core/main.cpp", [
        ("if (StorySceneSkip::Enabled()) StorySceneSkip::Tick();",
         "if (CollectionVerifying()) VerifyStorySkip(StorySceneSkip::ScriptCameraLocked(), StorySceneSkip::active);\n\t\t\t"
         "if (StorySceneSkip::Enabled()) StorySceneSkip::Tick();"),
        ("void\nDoRWStuffEndOfFrame(void)", '#include "BetaVerification.inc"\n\nvoid\nDoRWStuffEndOfFrame(void)'),
        ("RwCameraEndUpdate(Scene.camera);\n\tRsCameraShowRaster(Scene.camera);",
         "RwCameraEndUpdate(Scene.camera);\n\tif (CollectionVerifying()) VerifyBetaFrame();\n\tRsCameraShowRaster(Scene.camera);")])
    for name in ("BetaVerification.inc", "VerifySlots.inc"):
        shutil.copyfile(Path(__file__).with_name(name), root / "core" / name)
    change("core/BetaVerification.inc", [
        ('{ MENUPAGE_OPTIONS, "verify-options.ppm" },',
         '{ MENUPAGE_OPTIONS, "verify-options.ppm" },\n'
         '                { CollectionModMenu::ConfigurationPage(), "verify-modloader.ppm" },'),
        ('#include "crossplatform.h"', '#include "crossplatform.h"\n#include "CollectionModMenu.h"')])
    change("core/re3.cpp", [
        ('nCode = ::MessageBoxA(nil, re3_buff,', 'if (CollectionVerifying()) { fprintf(stderr, "%s\\n", re3_buff); _exit(3); }\n\tnCode = ::MessageBoxA(nil, re3_buff,'),
        ('::MessageBoxA(nil, re3_buff, "RE3 Error!"', 'if (CollectionVerifying()) { fprintf(stderr, "%s\\n", re3_buff); _exit(3); }\n\t::MessageBoxA(nil, re3_buff, "RE3 Error!"')])
    change("extras/ModHost.cpp", [
        ('std::filesystem::path(executable).parent_path()/"modloader/required.vals"',
         'std::filesystem::current_path()/"modloader/required.vals"'),
        ("MessageBoxA(nullptr,", "if (!CollectionVerifying()) MessageBoxA(nullptr,")])
    change("extras/RuntimeStartup.cpp", [("MessageBoxA(nullptr,", "if (!CollectionVerifying()) MessageBoxA(nullptr,")])
    change("extras/MenuHost.cpp", [("std::filesystem::path(path).parent_path()", "std::filesystem::current_path()")])
    change("extras/TrainerHost.cpp", [("void Re3TrainerClose(){", "void Re3TrainerClose(){if(CollectionVerifying())return;")])
    change("extras/GraphicsBackend.cpp", [
        ("const bool vulkan=_wcsicmp(", """wchar_t option[2]{};
    const bool testVulkan = CollectionVerifying() &&
        GetEnvironmentVariableW(L"GTA_COLLECTION_VERIFY_DXVK", option, 2) == 1 && option[0] == L'1';
    const bool vulkan=testVulkan || _wcsicmp("""),
        ('library=root/L"renderers/vulkan/d3d9.dll";',
         'library=(testVulkan ? std::filesystem::path(executable).parent_path() : root)/L"renderers/vulkan/d3d9.dll";')])
    gfx = engine / "vendor/librw/src/d3d/d3ddevice.cpp"
    gpu = gfx.read_text(encoding="latin-1")
    target = "d3d9Globals.present.Windowed                   = windowed;"
    gpu = replace_once(gpu, target, target + """
    if (CollectionVerifying()) {
        if (!windowed) return 0;
        vp |= D3DCREATE_NOWINDOWCHANGES;
    }""")
    gfx.write_bytes(("extern bool CollectionVerifying();\n" + gpu).encode("latin-1"))
    from .menu_probe import instrument
    instrument(root)
