import gzip
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from standalone.build import SOURCE, build, scan_staging
from tools.collection.build import scan_defender, verify_re3_release
from verify import digest


class SetupTests(unittest.TestCase):
    def test_defender_scans_full_stage_and_rejects_changes(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            player = root / "modloader/.data/engine/gta3.exe"
            player.parent.mkdir(parents=True)
            player.write_bytes(b"fixture")
            plugin = root / "modloader/Trainer/trainer-re3.dll"
            plugin.parent.mkdir()
            plugin.write_bytes(b"fixture plugin")
            with patch("standalone.build.scan_defender") as scan:
                snapshots = scan_staging(root, digest(player))
                scan.assert_called_once_with(root)
                self.assertEqual(snapshots["modloader/Trainer/trainer-re3.dll"], digest(plugin))
                scan.side_effect = lambda _: plugin.write_bytes(b"modified")
                with self.assertRaisesRegex(ValueError, "changed during Defender scan"):
                    scan_staging(root, digest(player))
                scan.side_effect = lambda _: plugin.unlink()
                with self.assertRaisesRegex(ValueError, "changed during Defender scan"):
                    scan_staging(root, digest(player))

    @unittest.skipUnless(os.name == "nt", "Windows PowerShell")
    def test_release_requires_both_protections_without_changing_system_settings(self):
        # Exercise the actual PowerShell status check with fixture objects only.
        with patch("tools.collection.build.subprocess.run") as run:
            scan_defender(SOURCE)
        command = run.call_args.args[0]
        guard = command[-1].split("$start =")[0]
        for av, realtime in (("true", "true"), ("true", "false"), ("false", "true")):
            mock = ("function Get-MpComputerStatus { [pscustomobject]@{AntivirusEnabled=$" +
                    av + ";RealTimeProtectionEnabled=$" + realtime + "} }\n")
            result = subprocess.run([*command[:-1], mock + guard], capture_output=True, timeout=15)
            self.assertEqual(result.returncode == 0, av == realtime == "true", result.stderr)

    @unittest.skipUnless(os.name == "nt", "Windows launcher")
    def test_setup_staging_and_cleanup(self):
        compiler = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "retail"
            (source / "data").mkdir(parents=True)
            (source / "data/main.scm").write_bytes(b"fixture")
            for name in ("gta3.exe", "data/addon.asi", "data/helper.dll", "data/txd.img"):
                (source / name).write_bytes(b"excluded fixture")
            root = Path(temp) / "package"
            root.mkdir()
            shell = Path(os.environ["SystemRoot"]) / "System32/WindowsPowerShell/v1.0/powershell.exe"
            subprocess.run([shell, "-NoProfile", "-NonInteractive", "-Command",
                            "$ErrorActionPreference='Stop'; New-Item -ItemType Junction -Path linked "
                            "-Target (Resolve-Path ../retail).Path | Out-Null"], cwd=root, check=True)
            recipe = '<assets><source path="data/main.scm" sha="' + digest(source / "data/main.scm") + '"/></assets>'
            (root / "recipes.gz").write_bytes(gzip.compress(recipe.encode()))
            probe = root / "StageTest.cs"
            probe.write_text(r"""
using System;
using System.IO;
using System.Xml.Linq;
using GtaCollection;
class StageTest {
    static int Main() {
        try { BetaAssets.CheckedPath(".", "linked/data/main.scm"); return 8; }
        catch (InvalidDataException) {}
        Directory.CreateDirectory("cache/profiles");
        string original = Launcher.Original("cache", @"..\retail");
        if (File.ReadAllText("cache/profiles/GTA III.path").Trim() != original ||
            Directory.GetFiles(original, "*", SearchOption.AllDirectories).Length != 1) return 5;
        File.WriteAllText(@"..\retail\data\main.scm", "different");
        if (Launcher.Original("cache", @"..\missing") != original ||
            File.ReadAllText(Path.Combine(original, "data/main.scm")) != "fixture") return 6;
        File.WriteAllText(Path.Combine(original, "data/main.scm"), "invalid");
        try { Launcher.Original("cache", null); return 7; }
        catch (InvalidDataException) {}
        Directory.CreateDirectory("modloader/Custom");
        File.WriteAllText("modloader/Custom/data.txt", "user mod");
        Directory.CreateDirectory("cache/modloader/Old");
        Directory.CreateDirectory("cache/modloader/shared");
        Directory.CreateDirectory("cache/modloader/Trainer");
        File.WriteAllText("cache/modloader/Old/data.txt", "old");
        File.WriteAllText("cache/modloader/shared/data.txt", "shared");
        File.WriteAllText("cache/modloader/Trainer/data.txt", "bundled");
        File.WriteAllLines("cache/add-ons.txt", new [] {
            @"Old\data.txt", @"shared\data.txt", @"trainer\data.txt", @"..\outside.txt"
        });
        var map = XElement.Parse("<layout><mod name='Trainer'/></layout>");
        Launcher.Stage("cache", map);
        if (File.Exists("cache/modloader/Old/data.txt") ||
            File.ReadAllText("cache/modloader/shared/data.txt") != "shared" ||
            File.ReadAllText("cache/modloader/Trainer/data.txt") != "bundled" ||
            File.ReadAllText("cache/modloader/Custom/data.txt") != "user mod") return 1;
        foreach (var path in new [] { "../outside", "other./x", "other /x", "a//b", @"x\y", "x:y" }) {
            try { BetaAssets.CheckedPath("cache", path); return 2; }
            catch (InvalidDataException) {}
        }
        File.WriteAllText("modloader/Custom/unverified.asi", "inert fixture");
        try { Launcher.Stage("cache", map); return 3; }
        catch (InvalidDataException) {}
        return File.Exists("cache/modloader/Custom/unverified.asi") ? 4 : 0;
    }
}
""", encoding="ascii")
            subprocess.run([compiler, "/nologo", "/warnaserror+", "/define:STANDALONE",
                            "/reference:System.Xml.Linq.dll", "/reference:Microsoft.CSharp.dll",
                            "/resource:recipes.gz,recipes.gz",
                            "/main:StageTest", probe, SOURCE / "Launcher.cs", SOURCE / "SetupGuard.cs", SOURCE / "RetailData.cs",
                            SOURCE.parent / "tools/collection/BetaAssets.cs"], cwd=root, check=True)
            subprocess.run([probe.with_suffix(".exe")], cwd=root, check=True, timeout=15)

    def test_quarantined_input_is_rejected_before_staging(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "missing"
            with self.assertRaisesRegex(ValueError, "Release held"):
                build(path, path, path, path, path)
            with self.assertRaisesRegex(ValueError, "Release held"):
                verify_re3_release(path, "7C11B4F279AEBA6B7AA6D2ADE5625A04D90AC3BB6322F37087CF8008892D65CA")
            self.assertFalse(path.exists())

    def test_local_review_hold_precedes_engine_access(self):
        with tempfile.TemporaryDirectory() as temp, patch.dict(os.environ, {"LOCALAPPDATA": temp}):
            root = Path(temp) / "Race-n-Chase"
            root.mkdir()
            (root / "held-players.txt").write_text("AB" * 32 + "\n", encoding="utf-8-sig")
            with self.assertRaisesRegex(ValueError, "Release held"):
                verify_re3_release(root / "absent.exe", "ab" * 32)

    @unittest.skipUnless(os.name == "nt", "Windows sharing violations")
    def test_session_and_security_messages(self):
        compiler = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
        with tempfile.TemporaryDirectory() as temp:
            probe = Path(temp) / "Probe.cs"
            probe.write_text("""
using System;
using System.IO;
using System.ComponentModel;
using GtaCollection;
class Probe {
    static int Main() {
        using (SetupGuard.OpenSession(".")) {
            try { using (SetupGuard.OpenSession(".")) return 1; }
            catch (InvalidOperationException e) {
                if (!SetupGuard.Describe(e).Contains("already starting")) return 2;
            }
        }
        using (SetupGuard.OpenSession(".")) {}
        try { SetupGuard.CheckEngine("missing", "hash", File.ReadAllText); return 3; }
        catch (InvalidDataException e) {
            if (!SetupGuard.Describe(e).Contains("Protection history")) return 4;
        }
        foreach (int code in new[] {225, 226}) {
            if (!SetupGuard.Describe(new Win32Exception(code)).Contains("quarantined")) return 5;
            if (!SetupGuard.Describe(new IOException("test", unchecked((int)0x80070000) | code))
                           .Contains("quarantined")) return 6;
        }
        if (SetupGuard.Describe(new IOException("other")) != "other") return 7;
        return 0;
    }
}
""", encoding="ascii")
            subprocess.run([compiler, "/nologo", "/warnaserror+", probe, SOURCE / "SetupGuard.cs"],
                           cwd=temp, check=True)
            subprocess.run([probe.with_suffix(".exe")], cwd=temp, check=True, timeout=15)
