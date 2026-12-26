import os
from pathlib import Path
import subprocess
import tempfile
import unittest


@unittest.skipUnless(os.name == "nt", "standalone .NET Framework profile")
class SessionRecoveryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from tools.collection.build import build_profile_library
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        root = Path(temp.name)
        build_profile_library(root, integrated=True, standalone=True)
        probe = root / "RecoveryProbe.cs"
        probe.write_text(r"""
using System;
using System.IO;
using GtaCollection;

class RecoveryProbe
{
    static int Main(string[] args)
    {
        string session = Path.Combine(args[1], ".play", "re3");
        string edition = Path.Combine(args[1], "profiles", "Clean re3");
        if (args[2] == "remember")
        {
            BetaSession.Remember(session, Path.Combine(edition, "classic-world"));
            return 0;
        }
        try
        {
            using (args[2] == "busy" ? File.Open(Path.Combine(session, "re3.exe"),
                FileMode.Open, FileAccess.Read, FileShare.None) : null)
                BetaSession.RecoverPlay(session, edition);
            return 0;
        }
        catch (IOException e) { Console.Error.WriteLine(e.Message); return 2; }
    }
}
""", encoding="ascii")
        csc = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
        subprocess.run([csc, "/nologo", "/warnaserror+", "/platform:x64",
                        "/addmodule:Collection.netmodule", probe], cwd=root,
                       check=True, creationflags=subprocess.CREATE_NO_WINDOW)
        cls.exe = probe.with_suffix(".exe")

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.session = self.root / ".play/re3"
        self.session.mkdir(parents=True)
        self.profile = self.root / "profiles/Clean re3/classic-world"
        self.profile.mkdir(parents=True)
        self.saves = self.session / "userfiles"
        self.recovered = self.root / "Recovered"

    def probe(self, action="recover", expected=0):
        result = subprocess.run([self.exe, "--test", self.root, action], cwd=self.root,
                                capture_output=True, timeout=15, creationflags=subprocess.CREATE_NO_WINDOW)
        self.assertEqual(result.returncode, expected, result.stderr)

    def save(self):
        self.saves.mkdir()
        (self.saves / "GTA3sf1.b").write_bytes(b"progress")
        (self.saves / "GTA3sf1.b.darkel").write_bytes(b"sidecar")

    def test_return_to_recorded_variant_and_retry(self):
        self.probe("remember")
        self.save()
        (self.session / "re3.ini").write_bytes(b"volume=40")
        self.probe()
        self.probe()
        self.assertFalse(self.session.exists())
        self.assertEqual((self.profile / "userfiles/GTA3sf1.b").read_bytes(), b"progress")
        self.assertEqual((self.profile / "userfiles/GTA3sf1.b.darkel").read_bytes(), b"sidecar")
        self.assertEqual((self.profile / "re3.ini").read_bytes(), b"volume=40")

    def test_interruption_after_save_move_preserves_newer_preferences(self):
        self.probe("remember")
        self.save()
        (self.session / "re3.ini").write_bytes(b"old")
        self.saves.rename(self.profile / "userfiles")
        (self.profile / "re3.ini").write_bytes(b"new")
        self.probe()
        self.assertFalse(self.session.exists())
        self.assertEqual((self.profile / "userfiles/GTA3sf1.b").read_bytes(), b"progress")
        self.assertEqual((self.profile / "re3.ini").read_bytes(), b"new")
        self.assertEqual([p.read_bytes() for p in self.recovered.glob("re3-*/re3.ini")], [b"old"])

    def test_do_not_guess_owner_or_overwrite(self):
        outside = self.root / "outside/classic-world"
        outside.mkdir(parents=True)
        for case in ("unmarked", "traversal", "conflict"):
            self.session.mkdir(exist_ok=True)
            self.save()
            if case == "traversal":
                (self.session / "collection-session.txt").write_text(
                    f"{self.root / 'profiles' / '..' / 'outside'}\nclassic-world\n0\n")
            elif case == "conflict":
                self.probe("remember")
                (self.profile / "userfiles").mkdir()
                (self.profile / "userfiles/GTA3sf1.b").write_bytes(b"new")
            self.probe()
            self.assertFalse(self.session.exists())
            self.assertFalse((outside / "userfiles").exists())
        self.assertEqual((self.profile / "userfiles/GTA3sf1.b").read_bytes(), b"new")
        self.assertEqual([p.read_bytes() for p in self.recovered.glob("re3-*/userfiles/GTA3sf1.b")],
                         [b"progress"] * 3)

    def test_only_discard_idle_session_without_player_data(self):
        (self.session / "re3.exe").write_bytes(b"fixture")
        self.probe("busy", expected=2)
        self.assertTrue(self.session.exists())
        self.probe()
        self.assertFalse(self.session.exists())
        self.assertFalse(self.recovered.exists())

    def test_reject_junctions_before_moving_saves(self):
        self.save()
        outside = self.root / "outside"
        outside.mkdir()
        for link in (self.saves / "linked", self.recovered, self.profile / "userfiles"):
            if link.parent == self.profile:
                self.probe("remember")
            subprocess.run(["cmd.exe", "/d", "/c", "mklink", "/J", link, outside],
                           check=True, capture_output=True, creationflags=subprocess.CREATE_NO_WINDOW)
            try:
                self.probe(expected=2)
                self.assertEqual((self.saves / "GTA3sf1.b").read_bytes(), b"progress")
                self.assertFalse(list(outside.iterdir()))
            finally:
                link.rmdir()
