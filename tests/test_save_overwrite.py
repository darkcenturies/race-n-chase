"""Exercise the native slot commit on disposable Windows files without a game install."""

import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest


ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(os.name == "nt", "Windows PC slot commit")
class SaveOverwriteTest(unittest.TestCase):
    def test_existing_slot_survives_write_close_and_replace_failures(self):
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if not vswhere.is_file():
            self.skipTest("Visual Studio discovery unavailable")
        flags = subprocess.CREATE_NO_WINDOW
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=flags).strip()
        if not setup:
            self.skipTest("C++ tools unavailable")
        source = (ROOT / "src/engine/integration/CollectionSave.inc").read_text(encoding="utf-8")
        start = source.index("static unsigned outputRecord;")
        end = source.index("bool C_PcSave::PcClassSaveRoutine(", start)
        with TemporaryDirectory() as temp:
            work = Path(temp)
            (work / "SaveSlot.inc").write_text(source[start:end], encoding="utf-8")
            test = ROOT / "tests/SaveOverwrite.cpp"
            command = f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /I. "{test}"'
            subprocess.run(command, cwd=work, shell=True, check=True, creationflags=flags)
            folder = work / "test saves"
            folder.mkdir()
            slot = folder / "GTA3sf1.b"

            def run(mode, expected=0):
                result = subprocess.run([work / "SaveOverwrite.exe", mode], cwd=work,
                                        creationflags=flags, timeout=15)
                self.assertEqual(result.returncode, expected, mode)

            run("short")
            self.assertEqual(list(folder.iterdir()), [])
            run("fresh")
            self.assertEqual(slot.read_bytes(), b"complete")
            slot.write_bytes(b"previous")
            for mode in ("short", "close", "locked", "readonly"):
                with self.subTest(mode=mode):
                    run(mode)
                    self.assertEqual(slot.read_bytes(), b"previous")
                    self.assertEqual(list(folder.iterdir()), [slot])
            run("interrupt", 42)
            self.assertEqual(slot.read_bytes(), b"previous")
            run("overwrite")
            self.assertEqual(slot.read_bytes(), b"complete")
            self.assertEqual(list(folder.glob("*.b")), [slot])
