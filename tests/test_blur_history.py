"""Exercise the standalone blur clock and verify where the renderer stores history."""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest


ROOT = Path(__file__).resolve().parents[1]


class BlurHistoryTest(unittest.TestCase):
    def test_promote_clean_frame_before_grading(self):
        source = (ROOT / "tools/collection/iii-gameplay-blur.patch").read_text(encoding="utf-8")
        # Inspect the applied lines only. The removed code also names the buffers.
        lines = "\n".join(line[1:] for line in source.splitlines() if line.startswith((" ", "+")))
        self.assertIn("motionBlur = MotionBlurOn && Re3SmaaCutsceneBlurEnabled()", lines)
        self.assertIn("type == MOTION_BLUR_CUT_SCENE", lines)
        self.assertIn("CollectionBlur::alpha(bluralpha, cinematic)", lines)
        # Mobile and Simple must capture the filtered input even on a reset frame.
        self.assertIn("if(filtered && (cleanHistory || timedBlur)){\n        GetBackBuffer(cam);", lines)
        swap = lines.index("std::swap(pFrontBuffer, pBackBuffer)")
        rebind = lines.index("RwTextureSetRaster(extendedBlurHistoryTexture, pFrontBuffer)")
        legacy = lines.index("RwRasterPushContext(pFrontBuffer)")
        self.assertLess(swap, rebind)
        self.assertLess(rebind, legacy)
        self.assertIn("}else if(motionBlur || type == MOTION_BLUR_SNIPER)", lines[rebind:legacy])

    @unittest.skipUnless(os.name == "nt", "Windows native blur regression")
    def test_native_blur_weights_and_camera_cuts(self):
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if not vswhere.is_file():
            self.skipTest("Visual Studio discovery unavailable")
        flags = subprocess.CREATE_NO_WINDOW
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=flags).strip()
        if not setup:
            self.skipTest("C++ tools unavailable")
        with TemporaryDirectory() as temp:
            command = (f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 '
                       f'/I"{ROOT / "src"}" /I"{ROOT / "tools/collection"}" "{ROOT / "tests/BlurHistory.cpp"}"')
            subprocess.run(command, cwd=temp, shell=True, check=True, creationflags=flags)
            subprocess.run([Path(temp) / "BlurHistory.exe"], cwd=temp, check=True,
                           timeout=15, creationflags=flags)
