"""Exercise the real updater handoff in disposable folders with UI-free Windows probes."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
import unittest

from tools.open_beta.build import scan_defender
from tests.test_update_engine import CSC, ROOT

NAME = "Race-n-Chase-Updater.exe"
PROBE = r'''
using System;
using System.IO;
using System.Reflection;
using RaceNChase.Updater;
[assembly: AssemblyVersion("VERSION")]
namespace RaceNChase.Updater {
    class Asset { public string name, digest; public long size; }
    class Release { public bool Preview; public Asset Updater; public Version UpdaterVersion; }
    static class GitHubReleases {
        internal static void DownloadUpdater(Release item, string folder, Action<string,int> progress) {
            if (File.Exists("offline")) throw new IOException("Network unavailable");
            File.Copy(Path.Combine("next", item.Updater.name), Path.Combine(folder, item.Updater.name));
        }
    }
}
class Test {
    static int Main(string[] args) {
        try {
            if (args.Length != 0 && args[0] == "--finish-updater" && File.Exists("restart-failure") &&
                Assembly.GetExecutingAssembly().GetName().Version.Minor == 1) return 7;
            if (SelfUpdate.HandleCommandLine(args, delegate {
                string version = Assembly.GetExecutingAssembly().GetName().Version.ToString();
                File.AppendAllText("prepared", version + Environment.NewLine);
                if (File.Exists("window-failure") && version == "1.1.0.1")
                    throw new InvalidOperationException("Window initialization failed");
            })) return 0;
            const string name = "Race-n-Chase-Updater.exe";
            string path = Path.GetFullPath(Path.Combine("next", name));
            var asset = new Asset {name=name, digest="sha256:" + UpdateEngine.Digest(path), size=new FileInfo(path).Length};
            var release = new Release {Updater=asset, UpdaterVersion=new Version(File.ReadAllText("advertised")),
                                       Preview=File.Exists("preview")};
            if (File.Exists("tamper")) asset.digest = "sha256:" + new string('0',64);
            if (SelfUpdate.Start(release, delegate{})) return 0;
            File.WriteAllText("finished", Assembly.GetExecutingAssembly().GetName().Version.ToString());
            return 0;
        } catch(Exception e) { File.WriteAllText("failed",e.ToString()); return 3; }
    }
}
'''


@unittest.skipUnless(os.name == "nt" and CSC.is_file(), "Requires Windows .NET Framework")
class SelfUpdateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        area = tempfile.TemporaryDirectory()
        cls.addClassCleanup(area.cleanup)
        cls.build = Path(area.name)
        for version in ("1.0.4.6", "1.1.0.1", "1.1.0.2"):
            directory = cls.build / version
            directory.mkdir()
            (directory / "Probe.cs").write_text(PROBE.replace("VERSION", version), encoding="utf-8")
            subprocess.run([CSC, "/nologo", "/target:winexe", "/platform:x64", "/warnaserror+",
                            "/r:System.IO.Compression.dll", "/r:System.IO.Compression.FileSystem.dll",
                            "/r:System.Web.Extensions.dll", "/r:System.Xml.Linq.dll",
                            "/out:" + NAME, ROOT / "updater/UpdateEngine.cs", ROOT / "updater/SelfUpdate.cs",
                            "Probe.cs"], check=True, cwd=directory, creationflags=subprocess.CREATE_NO_WINDOW)
        scan_defender(cls.build)

    def setUp(self):
        temp = tempfile.TemporaryDirectory(dir=self.build, prefix="update test ")
        self.addCleanup(self.cleanup_probe, temp)
        self.root = Path(temp.name)
        self.player = self.root / NAME
        self.next = self.root / "next" / NAME
        self.next.parent.mkdir()
        shutil.copyfile(self.build / "1.0.4.6" / NAME, self.player)
        shutil.copyfile(self.build / "1.1.0.1" / NAME, self.next)
        self.previous = self.player.read_bytes()
        (self.root / "advertised").write_text("1.1.0.1")

    @staticmethod
    def cleanup_probe(temp):
        # The restarted process writes its result just before Windows releases
        # its executable. Only retry that brief sharing conflict on teardown.
        deadline = time.monotonic() + 5
        while True:
            try:
                temp.cleanup()
                return
            except PermissionError as error:
                if error.winerror not in (5, 32) or time.monotonic() >= deadline:
                    raise
                time.sleep(0.05)

    def run_probe(self, *args, failure=False):
        code = subprocess.run([self.player, *args], cwd=self.root, timeout=30,
                              creationflags=subprocess.CREATE_NO_WINDOW).returncode
        self.assertEqual(code, 3 if failure else 0,
                         (self.root / "failed").read_text() if code == 3 else code)

    def completed(self, version):
        result = self.root / "finished"
        until = time.monotonic() + 15
        while time.monotonic() < until:
            if result.exists() and result.read_text() == version:
                break
            time.sleep(.05)
        else:
            self.fail("Updater failed to restart: " + repr(list(self.root.iterdir())))
        self.assertEqual(list(self.root.glob(".rnc-update-*")), [])

    def test_r9_reopens_new_updater_once(self):
        self.run_probe()
        self.completed("1.1.0.1")
        self.assertEqual(self.player.read_bytes(), self.next.read_bytes())
        self.assertEqual((self.root / "prepared").read_text().splitlines(), ["1.1.0.1"])
        self.run_probe()
        self.assertEqual((self.root / "prepared").read_text().splitlines(), ["1.1.0.1"])
        self.assertEqual(list(self.root.glob(".rnc-update-*")), [])

    def test_11_reopens_r2_once_before_the_player_migration(self):
        shutil.copyfile(self.build / "1.1.0.1" / NAME, self.player)
        shutil.copyfile(self.build / "1.1.0.2" / NAME, self.next)
        (self.root / "advertised").write_text("1.1.0.2")
        self.run_probe()
        self.completed("1.1.0.2")
        self.assertEqual(self.player.read_bytes(), self.next.read_bytes())
        self.assertEqual((self.root / "prepared").read_text().splitlines(), ["1.1.0.2"])

    def test_failed_window_initialization_reopens_previous_updater(self):
        (self.root / "window-failure").touch()
        self.run_probe()
        self.completed("1.0.4.6")
        self.assertEqual(self.player.read_bytes(), self.previous)
        self.assertEqual((self.root / "prepared").read_text().splitlines(), ["1.1.0.1", "1.0.4.6"])

    def test_preview_leaves_updater_alone(self):
        (self.root / "preview").touch()
        self.run_probe()
        self.completed("1.0.4.6")
        self.assertEqual(self.player.read_bytes(), self.previous)
        self.assertFalse((self.root / "prepared").exists())

    def test_self_replacement_of_numbered_download(self):
        self.player = self.player.rename(self.root / "Race-n-Chase-Updater (1).exe")
        self.run_probe()
        self.completed("1.1.0.1")
        self.assertEqual(self.player.read_bytes(), self.next.read_bytes())
        self.assertFalse((self.root / NAME).exists())

    def test_rollback_when_replacement_cannot_restart(self):
        (self.root / "restart-failure").touch()
        self.run_probe()
        self.completed("1.0.4.6")
        self.assertEqual(self.player.read_bytes(), self.previous)

    def test_locked_target_restarts_original(self):
        with self.player.open("rb"):
            self.run_probe()
            self.completed("1.0.4.6")
        self.assertEqual(self.player.read_bytes(), self.previous)

    def test_interrupted_download_cleans_staging(self):
        (self.root / "offline").touch()
        self.run_probe(failure=True)
        self.assertEqual(self.player.read_bytes(), self.previous)
        self.assertEqual(list(self.root.glob(".rnc-update-*")), [])

    def test_mismatch_and_downgrade(self):
        (self.root / "tamper").touch()
        self.run_probe(failure=True)
        (self.root / "tamper").unlink()
        (self.root / "advertised").write_text("1.1.0.2")
        self.run_probe(failure=True)
        (self.root / "advertised").write_text("1.0.3.0")
        self.run_probe()
        self.completed("1.0.4.6")
        self.assertEqual(self.player.read_bytes(), self.previous)

    def test_unrelated_file_and_direct_invocation(self):
        self.run_probe("--apply-updater", str(self.next))
        self.run_probe("--apply-updater")
        self.assertFalse((self.root / "finished").exists())
        self.player = self.player.rename(self.root / "Different.exe")
        self.run_probe()
        self.completed("1.0.4.6")
        self.assertEqual(self.player.read_bytes(), self.previous)
