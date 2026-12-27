from pathlib import Path
import ctypes
import os
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from mods.open_beta import redux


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
    switch (gGameState) {
    case GS_FRONTEND:
        if (FrontEndMenuManager.m_bWantToLoad) {
            ModLoader_InitialiseGame();
        }
        break;
    case GS_INIT_PLAYING_GAME:
        ModLoader_InitialiseGame();
        break;
    }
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
        markers = ("PSGLOBAL(window) = InitInstance(instance);", "reduxStartup.prepare()",
                   "runningProfile = true;", "ModLoader_Init();",
                   "SetWindowText(PSGLOBAL(window), RsGlobal.appName);", "rsRWINITIALIZE")
        offsets = [self.code.index(marker) for marker in markers]
        self.assertEqual(offsets, sorted(offsets))
        self.assertIn("!startingWindow && !InitApplication(instance)", self.code)
        self.assertIn("startingWindow = false;\n    } else {\n\t\tPSGLOBAL(window) = InitInstance(instance);", self.code)
        self.assertIn("startingWindow && IsWindow(PSGLOBAL(window))", self.code)

    def test_black_logo_reports_progress_until_renderer_handoff(self):
        labels = self.code.split("startupLabels[] = {", 1)[1].split("};", 1)[0]
        self.assertEqual(labels.count('L"'), 7)
        for token in ("\\", "/", "%", "."):
            self.assertNotIn(token, labels)
        progress = self.code.split("static void UpdateStartupProgress", 1)[1].split("static bool startingWindow", 1)[0]
        self.assertIn("value < startupProgress", progress)
        self.assertIn("if (CollectionVerifying())", progress)
        self.assertIn("CaptureStartupStep", progress)
        self.assertIn("#ifdef RNC_QA", progress)
        self.assertIn("return;", progress.split("CaptureStartupStep", 1)[1].split("#endif", 1)[0])
        self.assertIn("if (value != previous)", progress.split("#endif", 1)[1])
        self.assertIn("InvalidateRect", progress)
        self.assertNotIn("Sleep(", progress)
        steps = ("ModLoader_Init();", "UpdateStartupProgress(6000);", "UpdateStartupProgress(7000);",
                 "SetWindowText(PSGLOBAL(window), RsGlobal.appName);", "rsRWINITIALIZE")
        offsets = [self.code.index(marker) for marker in steps]
        self.assertEqual(offsets, sorted(offsets))

    def test_both_gameplay_paths_enter_redux_before_scripts(self):
        frontend, new_game = self.code.split("case GS_INIT_PLAYING_GAME:")
        for path in (frontend.split("case GS_FRONTEND:")[1], new_game):
            self.assertLess(path.index("if (!reduxStartup.load())"), path.index("ModLoader_InitialiseGame();"))
        with self.assertRaisesRegex(ValueError, "both"):
            redux.schedule_scripts(WIN_CPP.replace("ModLoader_InitialiseGame();", "", 1))

    def test_hidden_verifier_never_shows_or_resizes_the_window(self):
        begin = self.code.index("    if (!CollectionVerifying()) {")
        end = self.code.index("\n    }\n    return 0;", begin)
        shown = self.code[begin:end]
        for action in ("ShowWindow(", "UpdateWindow(", "SetWindowPos(", "SetWindowLong("):
            self.assertEqual(self.code.count(action), 1)
            self.assertIn(action, shown)
        self.assertIn("WM_PAINT && !CollectionVerifying()", self.code)
        self.assertNotIn("WritePrivateProfile", self.code)

    @unittest.skipUnless(os.name == "nt" and shutil.which("cl"), "Requires the MSVC developer environment")
    def test_native_script_schedule_without_game_or_external_plugins(self):
        # Compile the exact generated reader. Substitute only the library load
        # so the test cannot run scripts, start the game or touch any real ASI.
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            probe = root / "probe.cpp"
            probe.write_text("""#include <windows.h>
#include <filesystem>
#include <fstream>
#include <vector>
static int loaded;
static HMODULE ProbeLoad(const wchar_t*, HANDLE, DWORD) {
    ++loaded;
    return GetModuleHandle(nullptr);
}
""" + redux.script_runtime().replace("LoadLibraryExW(", "ProbeLoad(") + """
extern "C" __declspec(dllexport) int start() {
    loaded = 0;
    return reduxStartup.prepare() ? loaded : -1;
}
extern "C" __declspec(dllexport) int play() {
    return reduxStartup.load() ? loaded : -1;
}
""", encoding="ascii")
            subprocess.run(["cl", "/nologo", "/std:c++17", "/EHsc", "/LD", probe.name],
                           cwd=root, check=True)
            api = ctypes.CDLL(str(root / "probe.dll"))
            try:
                asi = root / "cleo_redux64.asi"
                asi.touch()
                (root / "re3.pdb").touch()
                scripts = root / "cleo"
                scripts.mkdir()
                (scripts / "ordinary.js").touch()
                (scripts / "ordinary.ts").touch()
                (scripts / "cleo_plugins").mkdir()
                (scripts / "cleo_text").mkdir()
                with patch.dict(os.environ, {"GTA_COLLECTION_CLEO": str(asi)}):
                    cwd = Path.cwd()
                    self.assertEqual(api.start(), 0)
                    with self.assertRaises(PermissionError):
                        asi.rename(root / "moved.asi")
                    self.assertEqual(api.play(), 1)
                    self.assertEqual(api.play(), 1)
                    for path in ("example.boot.mjs", "EXAMPLE.BOOT.MTS", "cleo_text/example.fxt",
                                 "cleo_plugins/Audio64.cleo", "cleo_plugins/custom.cleo"):
                        with self.subTest(path=path):
                            extra = scripts / path
                            extra.touch()
                            self.assertEqual(api.start(), 1)
                            self.assertEqual(api.play(), 1)
                            extra.unlink()
                    self.assertEqual(Path.cwd(), cwd)
            finally:
                import _ctypes
                _ctypes.FreeLibrary(api._handle)
