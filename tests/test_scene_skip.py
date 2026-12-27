"""Exercise the actual skip tick and verification input without a game or desktop."""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from tests.engine import staged


SOURCE = Path(__file__).resolve().parents[1] / "mods/open_beta/native"


@unittest.skipUnless(os.name == "nt", "Windows C++ compiler")
class SceneSkipTests(unittest.TestCase):
    def test_skip_input(self):
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        flags = subprocess.CREATE_NO_WINDOW
        if not vswhere.is_file():
            self.skipTest("Visual Studio discovery unavailable")
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=flags).strip()
        if not setup:
            self.skipTest("C++ tools unavailable")
        with TemporaryDirectory() as temp:
            work = Path(temp)
            files = staged()
            main = files["core/main.cpp"]
            self.assertIn("StorySceneSkip::Tick();", main)
            tick = main[main.index("namespace StorySceneSkip {"):main.index("} // namespace StorySceneSkip") + 1]
            plugin = (SOURCE / "SceneSkip.cpp").read_text().split('#include "RncPlugin.h"', 1)[1]
            verify = files["core/BetaVerification.inc"]
            begin = verify.index("static void VerifyStorySkip(")
            (work / "Skip.inc").write_text("#define RNC_EXPORT\n" + plugin + """
namespace RncPlugin {
    template <typename T> T resolve(const char* module, const char* symbol) {
        return !strcmp(module, "SceneSkip") && !strcmp(symbol, "Advance") ? &Advance : nullptr;
    }
}
""" + tick + "\n" + verify[begin:verify.index("\n}", begin) + 2])
            # Use the actual pending-skip guard and completion code around simulated load stages.
            native = files["animation/CutsceneMgr.cpp"]
            switch = "switch (ms_cutsceneLoadStatus) {"
            start = native[native.index("static bool pendingSkip"):native.index(switch) + len(switch)]
            begin = native.index("if (!CGeneral::faststricmp(ms_cutsceneName", native.index(switch))
            finish = native[begin:native.index("\n}", begin)]
            (work / "NativeSkip.inc").write_text(start + """
            case CUTSCENE_LOADING_AUDIO: ms_running = true; ++ms_cutsceneLoadStatus; break;
            case 2: case 3: ++ms_cutsceneLoadStatus; break;
            case 4: ms_cutsceneLoadStatus = CUTSCENE_LOADING_0; break;
            }
            if (!ms_running) return;
            """ + finish)
            test = Path(__file__).with_name("SceneSkip.cpp")
            command = f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /I. "{test}"'
            subprocess.run(command, cwd=work, shell=True, check=True, creationflags=flags)
            for args in (["early"], ["cross"], ["off"]):
                with self.subTest(mode=args[0]):
                    output = work / "scene-smoke.txt"
                    output.unlink(missing_ok=True)
                    subprocess.run([work / "SceneSkip.exe", *args], cwd=work, check=True,
                                   timeout=15, creationflags=flags)
                    report = output.read_text()
                    self.assertIn("input=cross" if args[0] == "cross" else "input=first-space", report)
                    self.assertIn("accelerated=0" if args[0] == "off" else "accelerated=1", report)
                    self.assertIn("control=1", report)
