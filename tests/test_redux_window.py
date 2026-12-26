from pathlib import Path
import tempfile
import unittest

from standalone import redux


WIN_CPP = """LRESULT CALLBACK
MainWndProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    return DefWindowProc(window, message, wParam, lParam);
}
extern "C" __declspec(dllexport) int WINAPI CollectionPlay(char *args)
{
    runningProfile = true;
    return RunGame(GetModuleHandle(nullptr), args, SW_SHOWNORMAL);
}
static int RunGame(HINSTANCE instance, CMDSTR cmdLine, int cmdShow)
{
    struct ModLoaderContext { ModLoaderContext() { ModLoader_Init(); } } modloader_ctx;
    if( !InitApplication(instance) ) return FALSE;
\tPSGLOBAL(window) = InitInstance(instance);
\tif (!PSGLOBAL(window)) return FALSE;
\tPSGLOBAL(instance) = instance;
    RsEventHandler(rsRWINITIALIZE, PSGLOBAL(window));
}
"""


class ReduxWindowTests(unittest.TestCase):
    def setUp(self):
        with tempfile.TemporaryDirectory() as work:
            src = Path(work)
            win = src / "skel/win/win.cpp"
            win.parent.mkdir(parents=True)
            win.write_text(WIN_CPP, encoding="latin1")
            redux.patch(src)
            self.code = win.read_text("latin1")

    def test_profile_window_survives_plugin_startup_and_renderer_handoff(self):
        markers = ("PSGLOBAL(window) = InitInstance(instance);", "LoadLibraryExW(plugin",
                   "SetCurrentDirectoryW(cwd)", "runningProfile = true;", "ModLoader_Init();",
                   "SetWindowText(PSGLOBAL(window), RsGlobal.appName);", "rsRWINITIALIZE")
        offsets = [self.code.index(marker) for marker in markers]
        self.assertEqual(offsets, sorted(offsets))
        self.assertIn("!startingWindow && !InitApplication(instance)", self.code)
        self.assertIn("startingWindow = false;\n    } else {\n\t\tPSGLOBAL(window) = InitInstance(instance);", self.code)
        self.assertIn("startingWindow && IsWindow(PSGLOBAL(window))", self.code)

    def test_hidden_verifier_never_shows_or_resizes_the_window(self):
        begin = self.code.index("    if (!CollectionVerifying()) {")
        end = self.code.index("\n    }\n    return 0;", begin)
        shown = self.code[begin:end]
        for action in ("ShowWindow(", "UpdateWindow(", "SetWindowPos(", "SetWindowLong("):
            self.assertEqual(self.code.count(action), 1)
            self.assertIn(action, shown)
        self.assertIn("WM_PAINT && !CollectionVerifying()", self.code)
        self.assertNotIn("WritePrivateProfile", self.code)
