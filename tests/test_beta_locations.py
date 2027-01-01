"""Exercise the data-driven location loader with the native component registry."""
import os
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory
import unittest

from tools.open_beta.build import scan_defender

ROOT = Path(__file__).resolve().parents[1]
LOCATIONS = ROOT / "mods/open_beta/locations.dat"


@unittest.skipUnless(os.name == "nt", "requires MSVC")
class LocationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if not vswhere.is_file():
            raise unittest.SkipTest("Visual Studio discovery unavailable")
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=subprocess.CREATE_NO_WINDOW).strip()
        if not setup:
            raise unittest.SkipTest("C++ tools unavailable")
        tmp = TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.work = Path(tmp.name)
        command = (f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /DINTEGRATED_BETA '
                   f'/I"{ROOT}/src/engine" /I"{ROOT}/src/engine/integration" '
                   f'/I"{ROOT}/src/modloader/api" "{ROOT}/tests/MapLocations.cpp"')
        subprocess.run(command, cwd=cls.work, shell=True, check=True, creationflags=subprocess.CREATE_NO_WINDOW)
        scan_defender(cls.work)

    def probe(self, mode, path=LOCATIONS, story=True, data=b""):
        env = dict(os.environ, GTA_COLLECTION_COMPONENTS="1", GTA_COLLECTION_STORY_SESSION=str(int(story)),
                   GTA_COLLECTION_TABLE_features=str(ROOT / "mods/open_beta/data/features.tsv"),
                   GTA_COLLECTION_LOCATIONS=str(path))
        return subprocess.check_output([self.work / "MapLocations.exe", mode], input=data, cwd=self.work,
                                       env=env, timeout=15, creationflags=subprocess.CREATE_NO_WINDOW)

    def test_map_and_old_save_positions(self):
        self.probe("map")
        self.probe("empty", story=False)
        self.probe("empty", path="")
        self.probe("empty", path=self.work / "missing.dat")

    def test_replacement_file_and_invalid_rules(self):
        path = self.work / "Carte-Р¶СњВ±РґС”В¬.dat"
        base = "pickup foo,alt 1 2 3 4 5 6 7 8 9 10 11 12\n"
        path.write_bytes(base.encode())
        self.probe("custom", path)
        for bad in ["pickup foo 1 2 3 6 7 8", "pickup foo 4 5 6 1 2 3", "pickup foo 1 3 4 inf 5 6",
                    "pickup foo 2 3 4 5 6 7 extra", "pickup foo, 2 3 4 5 6 7", "pickup foo 1-3 5 6 7 8",
                    "pickup foo 7 8 9 10 20 30", "pickup foo 3 3 3 4 4 4 10 11 12", "pickup foo 3 3 3 4 4 4 5",
                    "jump foo 76436 2 1 2 3 4 5 6 7 8 9 10 11", "jump foo 14 4 1 2 3 4 5 6 7 8 9 10 11",
                    "jump foo 14 2 1 2 0 4 5 6 7 8 9 10 11", "jump foo 14 2 1 2 3 4 5 6 7 8 9 10",
                    "parking foo 55 0 1 2 -400 3 4 5 90", "vehicle foo 55 toolongname 1 2 3 4 5 6",
                    "actor foo -2 mission 1 2 3 4 5 6", "#\x00", "#\n"*33000]:
            with self.subTest(row=bad[:80]):
                path.write_bytes((base+bad).encode())
                self.probe("empty", path)

    @unittest.skipUnless(os.getenv("GTA_COLLECTION_ORIGINAL"), "requires a local PC script")
    def test_story_map(self):
        data = (Path(os.environ["GTA_COLLECTION_ORIGINAL"]) / "data/main.scm").read_bytes()
        custom = self.work / "custom.dat"
        for fields in ["13 2 310", "14 2 2048", "14 2 310.01"]:
            custom.write_text(LOCATIONS.read_text().replace("14 2 310", fields))
            self.probe("unsupported", custom, data=data)
        expected = bytearray(data[:108797])
        for start, step, values in [
            (76436,3,[310,-856,3,4]), (76469,8,[323,-844,29]), (78583,3,[310,-832,6,3]),
            (76528,3,[11,-704,29.5,3,3,2]), (76567,8,[-1,-716,29]),
            (78453,3,[-15,-704,31,1,6,7])
        ]:
            for i, value in enumerate(values):
                offset = start+6+step*i
                self.assertEqual(expected[offset-1], 6)
                struct.pack_into("<h", expected, offset, int(value*16))
            if start == 78583:
                self.assertEqual(self.probe("|loose-vehicle-27ac9270bc9961b51631|", data=data), expected)
        self.assertEqual(self.probe("|beta-fulger-portland|", data=data), expected)
