"""Restart the Windows preference helper in isolated local test trees."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from tools.open_beta.build import scan_defender

if __package__:
    from .test_online_updater import CSC, ROOT, PREFIX, bundle, release
else:
    from test_online_updater import CSC, ROOT, PREFIX, bundle, release

RC = "open-beta-win64-1.1-RC1"

CLI = r'''
using System;
using System.IO;
using RaceNChase.Updater;

class PreferencesProbe {
    static Release Candidate(string name) {
        return GitHubReleases.Select(File.ReadAllText(name + ".json"), true);
    }
    static void Main(string[] args) {
        var prefs = new Preferences(args[0], args[1]);
        if (args.Length == 3 && args[2] == "fresh") {
            Console.WriteLine(prefs.CanInstallFresh);
            return;
        }
        if (args.Length > 2)
            Console.WriteLine(prefs.Save(args[2], bool.Parse(args[3]), args.Length == 5 ? Candidate(args[4]) : null));
        Console.WriteLine(prefs.Folder);
        Console.WriteLine(prefs.Previews);
        Console.WriteLine(prefs.InstalledTag);
        Console.WriteLine(prefs.IsOlder(Candidate("stable")));
        Console.WriteLine(prefs.IsOlder(Candidate("preview")));
    }
}
'''


@unittest.skipUnless(os.name == "nt" and CSC.is_file(), "Requires Windows .NET Framework")
class UpdaterPreferencesTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.folder = Path(temp.name)
        cls.app = cls.folder / "preferences-probe.exe"
        (cls.folder / "Probe.cs").write_text(CLI, encoding="utf-8")
        src = ROOT / "updater"
        subprocess.run([CSC, "/nologo", "/target:exe", "/platform:x64", "/langversion:5",
                        "/r:System.IO.Compression.dll", "/r:System.IO.Compression.FileSystem.dll",
                        "/r:System.Web.Extensions.dll", "/r:System.Xml.Linq.dll",
                        "/out:preferences-probe.exe", src / "UpdateEngine.cs", src / "GitHubReleases.cs",
                        src / "Preferences.cs", "Probe.cs"],
                       check=True, cwd=cls.folder, creationflags=subprocess.CREATE_NO_WINDOW)
        scan_defender(cls.folder)

    def setUp(self):
        tree = tempfile.TemporaryDirectory(dir=self.folder)
        self.addCleanup(tree.cleanup)
        self.root = Path(tree.name)
        self.settings = self.root / "preferences/updater.json"
        self.original = self.game("Open Beta")
        payloads = bundle()
        preview = release(8, {PREFIX + ".zip": payloads[PREFIX + ".zip"]}, preview=True)
        preview.update(tag_name=RC, body="Manifest SHA-256: " + "a" * 64)
        for name, response in [("stable", release(4, payloads)), ("preview", preview)]:
            (self.root / (name + ".json")).write_text(json.dumps([response]), encoding="utf-8")

    def game(self, name):
        folder = self.root / name
        (folder / "modloader/.data").mkdir(parents=True)
        (folder / "re3.exe").write_bytes(b"synthetic player")
        (folder / "modloader/.data/layout.gz").write_bytes(name.encode())
        return folder

    def probe(self, app_dir, select=None, previews=False, installed=None, success=True):
        args = [self.app, app_dir, self.settings]
        if select is not None:
            args.extend([select, str(previews)])
            if installed:
                args.append(installed)
        lines = subprocess.check_output(args, cwd=self.root, timeout=30, text=True,
                                        creationflags=subprocess.CREATE_NO_WINDOW).splitlines()
        if select is not None:
            self.assertEqual(lines.pop(0), str(success))
        self.assertEqual(len(lines), 5, lines)
        return lines

    def test_detected_game_prevents_second_installation(self):
        def allowed(directory):
            return subprocess.check_output([self.app, directory, self.settings, "fresh"], cwd=self.root,
                                           text=True, timeout=30, creationflags=subprocess.CREATE_NO_WINDOW).strip()
        self.assertEqual(allowed(self.original), "False")
        self.probe(self.original, self.original)
        self.assertEqual(allowed(self.root), "False")
        (self.original / "re3.exe").rename(self.original / "rnc.exe")
        self.assertEqual(allowed(self.original), "False")
        self.assertEqual(allowed(self.root), "False")
        self.assertEqual(self.probe(self.root)[0], str(self.original))

    def test_empty_folder_is_never_an_automatic_destination(self):
        empty = self.root / "Empty"
        empty.mkdir()
        original = [str(self.original), "False", "", "False", "False"]
        self.assertEqual(self.probe(self.original), original)
        self.assertEqual(self.probe(self.original, empty, success=False), original)
        self.assertFalse(any(empty.iterdir()))
        self.assertFalse((self.root / "Open Beta - Updated").exists())

    def test_original_gta_iii_is_not_an_update_destination(self):
        retail = self.root / "Grand Theft Auto 3"
        (retail / "data").mkdir(parents=True)
        (retail / "models").mkdir()
        (retail / "gta3.exe").write_bytes(b"fixture")
        (retail / "data/main.scm").write_bytes(b"original")
        original = self.probe(self.original)
        self.assertEqual(self.probe(self.original, retail, success=False), original)
        self.assertFalse(self.settings.exists())
        self.assertEqual((retail / "data/main.scm").read_bytes(), b"original")
        self.assertFalse((retail / "re3.exe").exists())

    def test_restart_prefers_latest_sibling_and_keeps_version_after_channel_change(self):
        upgraded = self.game("Open Beta - Updated")
        self.probe(self.original, upgraded, True, "preview")
        self.assertEqual(self.probe(self.original)[:5], [str(upgraded), "True", RC, "True", "False"])
        self.probe(self.original, upgraded, False)
        self.assertEqual(self.probe(self.root)[:5], [str(upgraded), "False", RC, "True", "False"])
        (upgraded / "modloader/.data/layout.gz").write_bytes(b"manual replacement")
        self.assertEqual(self.probe(self.original)[2:5], ["", "False", "False"])

    def test_explicit_folder_change_and_separate_families(self):
        other = self.game("Developer Copy")
        self.probe(self.original, self.original, True, "preview")
        selected = self.probe(self.original, other, False)
        self.assertEqual(selected[:5], [str(other), "False", "", "False", "False"])
        self.assertEqual(self.probe(self.root), selected)
        self.assertEqual(self.probe(other), selected)
        self.assertEqual(self.probe(self.original)[:3], [str(self.original), "True", RC])

    def test_missing_remembered_game_does_not_select_old_saves(self):
        updated = self.game("Open Beta - Updated")
        self.probe(self.original, updated, True, "preview")
        (updated / "modloader/.data/layout.gz").unlink()
        self.assertEqual(self.probe(self.original), ["", "False", "", "False", "False"])

    def test_invalid_settings_and_write_failure(self):
        self.settings.parent.mkdir()
        for bad in ("not json", "null", json.dumps([{"Folder": r"\\invalid.invalid\share\game"}])):
            self.settings.write_text(bad)
            self.assertEqual(self.probe(self.original)[:3], [str(self.original), "False", ""])
        self.settings = self.settings.parent
        self.assertEqual(self.probe(self.original, self.original, True, "preview", success=False)[:3],
                         [str(self.original), "True", RC])
        self.assertEqual([p.name for p in self.settings.iterdir()], ["updater.json"])
