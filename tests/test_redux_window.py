from pathlib import Path
import ctypes
import os
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from tests.engine import staged


class ReduxWindowTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.code = staged()["skel/win/win.cpp"]
        cls.startup = cls.code[cls.code.index("CollectionStartupWindow(int action)"):]

    def test_profile_window_survives_plugin_startup_and_renderer_handoff(self):
        markers = ("PSGLOBAL(window) = InitInstance(instance);", "reduxStartup.prepare()",
                   "runningProfile = true;", "ModLoader_Init();",
                   "SetWindowText(PSGLOBAL(window), RsGlobal.appName);", "rsRWINITIALIZE")
        offsets = [self.startup.index(marker) for marker in markers]
        self.assertEqual(offsets, sorted(offsets))
        self.assertIn("!startingWindow && !InitApplication(instance)", self.code)
        self.assertIn("startingWindow = false;\n    } else {\n\t\tPSGLOBAL(window) = InitInstance(instance);", self.code)
        self.assertIn("startingWindow && IsWindow(PSGLOBAL(window))", self.code)

    def test_black_logo_reports_progress_until_renderer_handoff(self):
        table = Path(__file__).resolve().parents[1] / "mods/open_beta/data/loading.tsv"
        rows = [line.split("\t") for line in table.read_text().splitlines() if line.startswith("startup\t")]
        self.assertEqual([r[1] for r in rows], list(map(str, range(8))))
        labels = "".join(r[2] for r in rows)
        self.assertEqual(rows[0][2], "Checking GTA III files")
        self.assertNotIn(rows[0][2], self.code)
        self.assertIn('startupIcon = (action & 4) ? IDI_MAIN_ICON : raceIcon;', self.startup)
        self.assertIn('action &= 1;', self.startup)
        self.assertIn('MAKEINTRESOURCE(startupIcon)', self.code)
        self.assertIn('GtaLoadingBar bar(', self.code)
        self.assertIn('bank.Draw(dc, label, w, baseline, scale)', self.code)
        self.assertNotIn('L"Segoe UI"', self.code.split("static void PaintStartup", 1)[1].split("#ifdef RNC_QA", 1)[0])
        self.assertIn('const GtaLoadingBar bar(', staged()["core/main.cpp"])
        painter = (Path(__file__).resolve().parents[1] / "mods/open_beta/StartupProgress.inc").read_text()
        self.assertIn(painter.strip(), self.code)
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
        steps = ("ModLoader_Init();", "UpdateStartupProgress(startupEnd - 1000);", "UpdateStartupProgress(startupEnd);",
                 "SetWindowText(PSGLOBAL(window), RsGlobal.appName);", "rsRWINITIALIZE")
        offsets = [self.startup.index(marker) for marker in steps]
        self.assertEqual(offsets, sorted(offsets))

    def test_both_gameplay_paths_enter_redux_before_scripts(self):
        frontend, new_game = self.code.split("case GS_INIT_PLAYING_GAME:")
        for path in (frontend.split("case GS_FRONTEND:")[1], new_game):
            self.assertLess(path.index("if (!reduxStartup.load())"), path.index("ModLoader_InitialiseGame();"))
        self.assertEqual(self.code.count("if (!reduxStartup.load())"), 2)

    def test_hidden_verifier_never_shows_or_resizes_the_window(self):
        startup = self.startup.split("\n}", 1)[0]
        shown = startup.split("    if (!CollectionVerifying()) {", 1)[1].split("\n    }\n    return 0;", 1)[0]
        for action in ("ShowWindow(", "UpdateWindow(", "SetWindowPos(", "SetWindowLong("):
            self.assertEqual(startup.count(action), 1)
            self.assertIn(action, shown)
        self.assertIn("WM_PAINT && !CollectionVerifying()", self.code)
        self.assertNotIn("WritePrivateProfile", startup)

    @unittest.skipUnless(os.name == "nt" and shutil.which("cl"), "Requires the MSVC developer environment")
    def test_native_script_schedule_without_game_or_external_plugins(self):
        # Compile the exact generated reader. Substitute only the library load
        # so the test cannot run scripts, start the game or touch any real ASI.
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            probe = root / "probe.cpp"
            begin = self.startup.index('#pragma comment(lib, "crypt32.lib")')
            runtime = self.startup[begin:self.startup.index('extern "C"', begin)]
            probe.write_text("""#include <windows.h>
#include <filesystem>
#include <fstream>
#include <vector>
static int loaded;
static HMODULE ProbeLoad(const wchar_t*, HANDLE, DWORD) {
    ++loaded;
    return GetModuleHandle(nullptr);
}
""" + runtime.replace("LoadLibraryExW(", "ProbeLoad(") + """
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
                (scripts / ".config").mkdir()
                from mods.open_beta.redux import HOST_MANIFEST
                (scripts / ".config/manifest.json").write_bytes(HOST_MANIFEST)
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
