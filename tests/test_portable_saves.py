"""Exercise the actual standalone importer without starting a player."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "mods/open_beta"
MODES = {"classic": "Clean re3", "demo": "GTA III Beta", "story": "GTA III Beta Story",
         "forever": "GTA III Forever", "milsim": "Clean re3"}


def put(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(data, encoding="ascii")


@unittest.skipUnless(os.name == "nt", "Windows .NET Framework standalone host")
class PortableSaves(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temp.cleanup)
        cls.root = Path(cls.temp.name)
        probe = cls.root / "ImportProbe.cs"
        probe.write_text(r"""
using System;
using System.IO;
using GtaCollection;
class ImportProbe {
    static int Main(string[] args) {
        try { FirstLaunch.MigrateSaves(args[0], args[1], args[2]); }
        catch (InvalidDataException) { return 2; }
        catch (IOException) { return 2; }
        return 0;
    }
}
""", encoding="ascii")
        compiler = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
        subprocess.run([compiler, "/nologo", "/warnaserror+", "/define:STANDALONE",
                        "/reference:System.Xml.Linq.dll", "/reference:Microsoft.CSharp.dll",
                        "/reference:System.Windows.Forms.dll", "/reference:System.IO.Compression.dll",
                        "/main:ImportProbe", probe, SOURCE / "FirstLaunch.cs", SOURCE / "SetupGuard.cs",
                        SOURCE / "RaceControl.cs", ROOT / "tools/collection/BetaAssets.cs"],
                       cwd=cls.root, check=True)

    def setUp(self):
        self.install = self.root / self._testMethodName
        self.install.mkdir()
        self.probe = self.install / "ImportProbe.exe"
        self.probe.write_bytes((self.root / self.probe.name).read_bytes())

    def paths(self, mode, variant="classic"):
        parent = "Military Simulation" if mode == "milsim" else "Open Beta"
        cache = self.install / "local" / parent
        cache.mkdir(parents=True, exist_ok=True)
        profile = Path("profiles") / MODES[mode] / variant / "userfiles"
        return self.install / "userfiles" / mode, cache / profile, cache

    def migrate(self, target, source, cache, *args, rejected=False):
        result = subprocess.run([self.probe, target, source, cache, *args], cwd=self.install, timeout=10)
        self.assertEqual(result.returncode, 2 if rejected else 0)

    def test_isolated_modes_and_one_time_import(self):
        for mode in MODES:
            dest, old, cache = self.paths(mode, "classic-mods-1234")
            put(old / "GTA3sf1.b", mode)
            put(old / "GTA3sf1.b.darkel", "sidecar")
            put(old / "Gallery/1.jpg", "photo")
            put(old / "extra.asi", "ignore")
            put(old.parent.parent / "other/userfiles/GTA3sf2.b", "other")
            self.migrate(dest, old, cache)
            self.assertEqual((dest / "GTA3sf1.b").read_text(), mode)
            self.assertEqual((dest / "GTA3sf1.b.darkel").read_text(), "sidecar")
            self.assertEqual((dest / "Gallery/1.jpg").read_text(), "photo")
            self.assertFalse((dest / "GTA3sf2.b").exists())
            self.assertFalse((dest / "extra.asi").exists())
            (dest / "GTA3sf1.b").unlink()
            self.migrate(dest, old, cache)
            self.assertFalse((dest / "GTA3sf1.b").exists())
            self.assertEqual((old / "GTA3sf1.b").read_text(), mode)

    def test_partial_and_conflicting_slots(self):
        dest, old, cache = self.paths("story")
        portable = self.install / old.relative_to(cache.parent)
        put(dest / "GTA3sf1.b", "current")
        put(dest / "GTA3sf2.b.darkel", "unmatched")
        put(dest / "GTA3sf3.b", "interrupted")
        for slot, data in enumerate(("legacy", "stale", "interrupted", "cache"), 1):
            put(old / f"GTA3sf{slot}.b", data)
            put(old / f"GTA3sf{slot}.b.darkel", data)
        put(portable / "GTA3sf4.b", "other")
        put(portable / "GTA3sf5.b", "portable")
        put(portable / "GTA3sf6.b.darkel", "orphan")
        self.migrate(dest, old, cache)
        self.assertEqual((dest / "GTA3sf1.b").read_text(), "current")
        self.assertFalse((dest / "GTA3sf1.b.darkel").exists())
        self.assertFalse((dest / "GTA3sf2.b").exists())
        self.assertEqual((dest / "GTA3sf2.b.darkel").read_text(), "unmatched")
        self.assertEqual((dest / "GTA3sf3.b.darkel").read_text(), "interrupted")
        self.assertEqual((dest / "GTA3sf4.b").read_text(), "cache")
        self.assertEqual((dest / "GTA3sf5.b").read_text(), "portable")
        self.assertFalse((dest / "GTA3sf6.b.darkel").exists())
        self.assertEqual((portable / "GTA3sf4.b").read_text(), "other")
        self.assertIn("GTA3sf1.b", (dest / ".import-cache-classic.txt").read_text())

    def test_verification_preparation_and_wrong_mode(self):
        dest, old, cache = self.paths("classic")
        put(old / "GTA3sf1.b", "legacy")
        put(self.install / old.relative_to(cache.parent) / "GTA3sf1.b", "blocked")
        self.migrate(dest, old, cache, "--prepare-only")
        self.migrate(dest, old, self.install / ".test")
        self.migrate(dest, self.paths("story")[1], cache, rejected=True)
        self.migrate(self.paths("milsim")[0], old, cache, rejected=True)
        self.assertFalse(dest.exists())

    def test_links_on_both_sides(self):
        dest, old, cache = self.paths("demo")
        outside = self.install / "external"
        put(outside / "GTA3sf1.b", "unrelated")
        for link in (old, dest):
            link.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run(["cmd.exe", "/d", "/c", "mklink", "/J", link, outside],
                           stdout=subprocess.DEVNULL, check=True)
            self.migrate(dest, old, cache, rejected=True)
            link.rmdir()
            put(old / "GTA3sf2.b", "legacy")
        self.assertEqual(list(outside.iterdir()), [outside / "GTA3sf1.b"])
