"""Check starter and launch tuning without a game install."""

import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest


ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(os.name == "nt", "Windows PC game")
class DynamicsTest(unittest.TestCase):
    def test_vehicle_dynamics(self):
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
            test = ROOT / "tests/VehicleDynamics.cpp"
            command = f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /Fo"{temp}/test.obj" /Fe"{temp}/VehicleDynamics.exe" "{test}"'
            subprocess.run(command, cwd=ROOT, shell=True, check=True, creationflags=flags)
            subprocess.run([Path(temp) / "VehicleDynamics.exe"], cwd=ROOT, check=True,
                           timeout=15, creationflags=flags)
