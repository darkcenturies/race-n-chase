"""Exercise the actual skip tick and verification input without a game or desktop."""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from tools.collection.beta_scene_skip import bind_native


SOURCE = Path(__file__).resolve().parents[1] / "tools/collection"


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
            tick = (SOURCE / "StorySceneSkip.inc").read_text(encoding="ascii")
            verify = (SOURCE / "BetaVerification.inc").read_text(encoding="ascii")
            begin = verify.index("static void VerifyStorySkip(")
            (work / "Skip.inc").write_text(tick[tick.index("namespace StorySceneSkip"):] +
                                         verify[begin:verify.index("\n}", begin) + 2])
            # Run the production insertion with only the load stages simulated.
            changes = {}
            bind_native(lambda file, old, new: changes.update({old: new}))
            switch = "switch (ms_cutsceneLoadStatus) {"
            finish = next(new for old, new in changes.items() if old.startswith("if (CGeneral::"))
            (work / "NativeSkip.inc").write_text(changes[switch] + """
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
