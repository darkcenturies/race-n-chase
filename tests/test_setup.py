import gzip
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from mods.open_beta.build import LAUNCH, SOURCE, build, scan_staging, write_links
from tools.open_beta.build import scan_defender, verify_re3_release
from tools.open_beta.verify import digest


class SetupTests(unittest.TestCase):
    def test_package_reserve(self):
        from mods.open_beta.build import check_space
        with patch("mods.open_beta.build.shutil.disk_usage") as usage:
            usage.return_value.free = 50_000_000_000
            with self.assertRaisesRegex(ValueError, "Keep 100 GB"):
                check_space(Path.cwd())
            check_space(Path.cwd(), 40)
            with self.assertRaisesRegex(ValueError, "4 GB for staging"):
                check_space(Path.cwd(), 47)
            with self.assertRaisesRegex(ValueError, "at least 20"):
                check_space(Path.cwd(), -1)

    def test_defender_scans_full_stage_and_rejects_changes(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            player = root / "rnc.exe"
            player.write_bytes(b"fixture")
            plugin = root / "modloader/Trainer/trainer-re3.dll"
            plugin.parent.mkdir(parents=True)
            plugin.write_bytes(b"fixture plugin")
            with patch("mods.open_beta.build.scan_defender") as scan:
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
        with patch("tools.open_beta.build.subprocess.run") as run:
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
            from tools.open_beta.build import stage_profile_inputs
            stage_profile_inputs(root)
            (root / "race-n-chase.ini").write_bytes((SOURCE / "race-n-chase.ini").read_bytes())
            library = root.parent / "library"
            for name in ("data/main.scm", "data/gta3.dat", "models/gta3.img", "models/gta3.dir", "anim/ped.ifp",
                         "TEXT/american.gxt", "audio/sfx.raw"):
                fixture = library / "Clean re3" / name
                fixture.parent.mkdir(parents=True, exist_ok=True)
                fixture.write_bytes(b"fixture")
            shell = Path(os.environ["SystemRoot"]) / "System32/WindowsPowerShell/v1.0/powershell.exe"
            subprocess.run([shell, "-NoProfile", "-NonInteractive", "-Command",
                            "$ErrorActionPreference='Stop'; New-Item -ItemType Junction -Path linked "
                            "-Target (Resolve-Path ../retail).Path | Out-Null; "
                            "New-Item -ItemType Junction -Path ../library/alias "
                            "-Target (Resolve-Path '../library/Clean re3').Path | Out-Null"], cwd=root, check=True)
            recipe = '<assets><source path="data/main.scm" sha="' + digest(source / "data/main.scm") + '"/></assets>'
            (root / "engine").mkdir(parents=True, exist_ok=True)
            (root / "engine/recipes.gz").write_bytes(gzip.compress(recipe.encode()))
            probe = root / "StageTest.cs"
            probe.write_text(r"""
using System;
using System.IO;
using System.Xml.Linq;
using GtaCollection;
class StageTest {
    static void CheckAdjacentFolders() {
        string game = Path.GetFullPath(@"..\library\Clean re3");
        Func<string, string> noPrompt = reason => { throw new Exception("Unexpected prompt: " + reason); };
        string exe = Path.Combine(game, "re3.exe");
        File.WriteAllText(exe, "path hint only");
        RaceControl.Write(".", "Game", "DataPath", "\"" + exe + "\"");
        if (FirstLaunch.Original("cache", null, noPrompt) != game ||
            RaceControl.Read(".", "Game", "DataPath") != game) throw new Exception("Executable path");
        foreach (var name in new[] { "re3", "gta3pcdata", "gta3pc", "gta3" }) {
            string adjacent = Path.GetFullPath(@"..\" + name);
            RaceControl.Write(".", "Game", "DataPath", "");
            Directory.Move(game, adjacent);
            if (FirstLaunch.Original("cache", null, noPrompt) != adjacent ||
                RaceControl.Read(".", "Game", "DataPath") != adjacent) throw new Exception("Adjacent " + name);
            Directory.Move(adjacent, game);
        }
        string first = Path.GetFullPath(@"..\re3"), second = Path.GetFullPath(@"..\gta3");
        Directory.Move(game, first);
        // The saved path to gta3 no longer exists. Never silently switch to re3.
        CheckPrompt(null, "could not be found");
        RaceControl.Write(".", "Game", "DataPath", "");
        foreach (string marker in new[] { "models/gta3.img", "models/gta3.dir", "data/main.scm", "anim/ped.ifp" }) {
            string copy = Path.Combine(second, marker);
            Directory.CreateDirectory(Path.GetDirectoryName(copy));
            File.Copy(Path.Combine(first, marker), copy);
        }
        // A partial sibling lacking gta3.dat is not a second candidate.
        if (FirstLaunch.Original("cache", null, noPrompt) != first) throw new Exception("Incomplete sibling");
        File.Copy(second + @"\data\main.scm", second + @"\data\gta3.dat");
        if (FirstLaunch.Original("cache", null, noPrompt) != first) throw new Exception("Lost saved path");
        RaceControl.Write(".", "Game", "DataPath", "");
        if (FirstLaunch.Original("cache", null, reason => null) != null)
            throw new Exception("Silently selected one of two adjacent installations");
        Directory.Move(second, Path.GetFullPath(@"..\unrelated"));
        Directory.Move(first, game);
    }

    static void CheckPickedFolders() {
        string library = Path.GetFullPath(@"..\library");
        string game = Path.Combine(library, "Clean re3");
        Directory.CreateDirectory(library + @"\data");
        Directory.CreateDirectory(game + @"\movies");
        foreach (var selection in new[] { library, game, game + @"\data", game + @"\models\", game + @"\anim",
                                          game + @"\TEXT", game + @"\audio", game + @"\movies" }) {
            RaceControl.Write(".", "Game", "DataPath", "");
            string path = FirstLaunch.Original("cache", null, reason => {
                if (reason.Length != 0) throw new Exception(reason);
                return selection;
            });
            if (path != game || RaceControl.Read(".", "Game", "DataPath") != game ||
                    File.ReadAllText("cache/profiles/GTA III.path").Trim() != game)
                throw new Exception("Wrong root for " + selection);
        }
        // A saved or supplied path must never switch installations on its own.
        RaceControl.Write(".", "Game", "DataPath", library);
        CheckPrompt(null, "Missing data/main.scm");
        try {
            FirstLaunch.Original("cache", library, reason => { throw new Exception("Unexpected picker"); });
            throw new Exception("Unexpected automatic search");
        } catch (InvalidDataException) {}
        RaceControl.Write(".", "Game", "DataPath", "");
        CheckPrompt(@"..\library\alias\data", "folder link");
        CheckPrompt(game + @"\data\main.scm", "models, data and anim");
        string nested = Path.Combine(library, "wrapper", "second");
        foreach (string marker in new[] { "models/gta3.img", "models/gta3.dir", "data/main.scm", "data/gta3.dat", "anim/ped.ifp" }) {
            string copy = Path.Combine(nested, marker);
            Directory.CreateDirectory(Path.GetDirectoryName(copy));
            File.Copy(Path.Combine(game, marker), copy);
        }
        if (FirstLaunch.Original("cache", null, reason => reason.Length == 0 ? library : null) != game)
            throw new Exception("Found a nested game");
        RaceControl.Write(".", "Game", "DataPath", "");
        Directory.Move(nested, Path.Combine(library, "second"));
        CheckPrompt(library, "More than one");
        File.WriteAllText(game + @"\data\main.scm", "different");
        CheckPrompt(game + @"\models", "data/main.scm differs");
        if (!String.IsNullOrEmpty(RaceControl.Read(".", "Game", "DataPath")))
            throw new Exception("Remembered an unsuccessful selection");
    }

    static void CheckPrompt(string selected, string expected) {
        string warning = null;
        var result = FirstLaunch.Original("cache", null, reason => {
            if (reason.Length == 0) return selected;
            warning = reason;
            return null;
        });
        if (result != null || warning == null || !warning.Contains(expected))
            throw new Exception("Expected " + expected + " but got " + warning);
    }

    static int Main() {
        try { BetaAssets.CheckedPath(".", "linked/data/main.scm"); return 8; }
        catch (InvalidDataException) {}
        var files = new BetaAssets.LayoutFiles(".");
        try { files.Resolve("linked/data/main.scm"); return 12; }
        catch (InvalidDataException) {}
        try { files.Resolve("linked"); return 13; }
        catch (InvalidDataException) {}
        Directory.CreateDirectory("cache/profiles");
        int prompts = 0;
        Func<string, string> choose = reason => { prompts++; return @"..\retail"; };
        if (FirstLaunch.Original("cache", null, _ => null) != null) return 5;
        CheckPrompt(".", "separate folders");
        CheckPrompt("..", "separate folders");
        CheckPrompt("cache", "separate folders");
        CheckPrompt("linked", "folder is a link");
        CheckPrompt(@"..\missing", "could not be found");
        CheckPrompt(@"..\retail\data", "Missing data/main.scm");
        using (File.Open(@"..\retail\data\main.scm", FileMode.Open, FileAccess.Read, FileShare.None))
            CheckPrompt(@"..\retail", "Cannot read data/main.scm");
        if (File.Exists("cache/profiles/GTA III.path") || File.Exists("cache/verified-original.txt")) return 18;
        var thread = System.Threading.Thread.CurrentThread;
        var recipes = BetaAssets.LoadRecipes();
        int starts = 0, finishes = 0;
        Action<int, int> progress = (done, total) => {
            if (System.Threading.Thread.CurrentThread != thread || total != 2 || done < 0 || done > total)
                throw new Exception("Invalid import progress");
            if (done == 0) starts++;
            if (done == total) finishes++;
        };
        try {
            FirstLaunch.Original("cache", null, _ => @"..\retail", recipes, null,
                (done, total) => { throw new OperationCanceledException(); });
            return 25;
        } catch (OperationCanceledException) {}
        if (File.Exists("cache/profiles/GTA III.path") || File.Exists("cache/verified-original.txt")) return 26;
        string original = FirstLaunch.Original("cache", null, choose, recipes, null, progress);
        string control = File.ReadAllText("race-n-chase.ini");
        if (File.ReadAllText("cache/profiles/GTA III.path").Trim() != original ||
            original != Path.GetFullPath(@"..\retail") || Directory.Exists("GTA III") ||
            !control.Contains("Race'n'Chase") || !control.Contains("DataPath=" + original)) {
            Console.Error.WriteLine("Unexpected setup state: " + original + " / " + control);
            return 6;
        }
        if (FirstLaunch.Original("cache", null, choose, recipes, null, progress) != original || prompts != 1 ||
            starts < 2 || finishes != 2) return 7;
        File.WriteAllText("race-n-chase.ini", control.Replace("DataPath=" + original, "DataPath=X:\\missing\\missing"));
        if (FirstLaunch.Original("cache", null, choose) != original || prompts != 2) return 9;
        using (File.Open("cache/verified-original.txt", FileMode.Open, FileAccess.Read, FileShare.None)) {
            try { FirstLaunch.Original("cache", null, _ => { throw new Exception("Folder will not fix cache"); }); return 19; }
            catch (IOException) {}
        }
        File.WriteAllText(@"..\retail\data\main.scm", "different");
        CheckPrompt(null, "data/main.scm differs");
        if (File.ReadAllText("race-n-chase.ini") != control) return 10;
        CheckAdjacentFolders();
        CheckPickedFolders();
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
        FirstLaunch.Stage("cache", map);
        if (File.Exists("cache/modloader/Old/data.txt") ||
            File.ReadAllText("cache/modloader/shared/data.txt") != "shared" ||
            File.ReadAllText("cache/modloader/Trainer/data.txt") != "bundled" ||
            File.ReadAllText("cache/modloader/Custom/data.txt") != "user mod") return 1;
        foreach (var path in new [] { "../outside", "other./x", "other /x", "a//b", @"x\y", "x:y" }) {
            try { files.Resolve(path); return 14; }
            catch (InvalidDataException) {}
            try { BetaAssets.CheckedPath("cache", path); return 2; }
            catch (InvalidDataException) {}
        }
        File.WriteAllText("modloader/Custom/data.txt", "changed mod");
        FirstLaunch.Stage("cache", map);
        if (File.ReadAllText("cache/modloader/Custom/data.txt") != "changed mod") return 15;
        // Exercise batched folder inventories across concurrent workers,
        // including a repeated destination and a missing target on reuse.
        for (int group = 0; group < 12; ++group) {
            string dir = "modloader/.data/set" + group;
            Directory.CreateDirectory(dir);
            for (int i = 0; i < 16; ++i) {
                string path = dir + "/" + i + ".dat";
                File.WriteAllText(path, path);
                map.Add(new XElement("file", new XAttribute("src", path), new XAttribute("path", path)));
            }
        }
        const string overridePath = "modloader/.data/set5/10.dat";
        const string winner = "modloader/.data/winner.dat";
        File.WriteAllText(winner, "winner");
        map.Add(new XElement("file", new XAttribute("src", winner), new XAttribute("path", overridePath)));
        FirstLaunch.Stage("cache", map);
        File.Delete("cache/modloader/.data/set7/14.dat");
        FirstLaunch.Stage("cache", map);
        foreach (var row in map.Elements("file")) {
            string path = (string)row.Attribute("path");
            if (File.ReadAllText("cache/" + path) != (path == overridePath ? "winner" : path)) return 16;
        }
        var invalid = new XElement("file", new XAttribute("src", "linked/data/main.scm"),
                                   new XAttribute("path", "modloader/.data/bad.dat"));
        map.Add(invalid);
        try { FirstLaunch.Stage("cache", map); return 17; }
        catch (InvalidDataException) {}
        invalid.Remove();
        File.WriteAllText("modloader/Custom/unverified.asi", "inert fixture");
        try { FirstLaunch.Stage("cache", map); return 3; }
        catch (InvalidDataException) {}
        return File.Exists("cache/modloader/Custom/unverified.asi") ? 4 : 0;
    }
}
""", encoding="ascii")
            subprocess.run([compiler, "/nologo", "/warnaserror+", "/define:STANDALONE",
                            "/reference:System.Xml.Linq.dll", "/reference:Microsoft.CSharp.dll",
                            "/reference:System.Windows.Forms.dll", "/reference:System.IO.Compression.dll",
                            "/main:StageTest", probe, SOURCE / "FirstLaunch.cs", SOURCE / "SetupGuard.cs",
                            SOURCE / "RaceControl.cs", SOURCE.parents[1] / "mods/open_beta/BetaAssets.cs"], cwd=root, check=True)
            subprocess.run([probe.with_suffix(".exe")], cwd=root, check=True, timeout=15)

    @unittest.skipUnless(os.name == "nt", "Windows shell and .NET profile host")
    def test_moved_links_and_game_process(self):
        from mods.open_beta.additions import preset
        from tools.open_beta.build import build_profile_library
        compiler = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / "Initial"
            root.mkdir()
            write_links(root)
            root = root.rename(Path(temp) / "Race'n'Chase & profiles")
            # Exercise the real profile module reference and resource library with
            # an inert callback instead of a game, an ASI or a licensed asset.
            build_profile_library(root, integrated=True, standalone=True)
            probe = root / "ProfileProbe.cs"
            probe.write_text(r"""
using System;
using GtaCollection;
using System.IO;
using System.Linq;
class ProfileProbe {
    [STAThread] static int Main(string[] args) {
        File.WriteAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "window.txt"), "");
        return FirstLaunch.Run(args, profile => {
            File.AppendAllText("window.txt", "play|");
            if (Collection.Root != FirstLaunch.Cache(args)) return 8;
            // Both the launcher and renderer use this process. A second
            // invocation must still be refused until the callback exits.
            try { using (SetupGuard.OpenSession(Collection.Root)) return 11; }
            catch (InvalidOperationException) {}
            if (profile[1] == "GTA III Beta" || profile[1] == "GTA III Beta Story") {
                var launch = Collection.Editions.Single(e => e.Name == profile[1]);
                var ui = new[] { "e3-hud", "e3-fonts" }.Select(id => new Mod { Id=id }).ToList();
                var selected = PortableBeta.Selection(Collection.ContentEdition(launch), ui, true);
                File.WriteAllText("interface.txt", String.Join(",", selected.Mods));
            }
            if (profile[1] == "Clean re3" && File.Exists("exercise.txt")) {
                var game = Collection.CleanEditions.Single(e => e.Engine == "re3");
                var mods = Collection.Discover(game);
                var sunset = mods.Single(m => m.Name == "My Sunset");
                var chosen = Collection.ReadProfile(game, mods, false);
                var scratch = Directory.CreateDirectory("catalog-fixture").FullName;
                var output = Path.Combine(scratch, "collection-mod-catalog.txt");
                File.Delete(output);
                var pending = System.Threading.Tasks.Task.Run(() => CollectionModProfile.PrepareCatalog(game, mods, chosen));
                pending.Wait();
                if (File.Exists(output)) return 20;
                CollectionModProfile.Stage(scratch, game, mods, chosen, pending);
                var prepared = File.ReadAllText(output);
                File.Delete(output);
                CollectionModProfile.Stage(scratch, game, mods, chosen);
                if (!prepared.Contains(sunset.Id) || File.ReadAllText(output) != prepared) return 21;
                var saves = Directory.CreateDirectory("warning-fixtures").FullName;
                var slot = Path.Combine(saves, "GTA3sf8.b");
                var map = new Mod { Name="Test City", DropInAssets =
                    new System.Collections.Generic.Dictionary<string,string> { { "data/Map.IPL", "fixture" } } };
                File.Delete(slot);
                if (!ModPresets.ConfirmSaves(saves, new[] { map }, _ => false)) return 16;
                File.WriteAllText(slot, "keep");
                if (!ModPresets.ConfirmSaves(saves, mods, _ => false)) return 17;
                if (ModPresets.ConfirmSaves(saves, new[] { map }, _ => false)) return 18;
                map.DropInAssets.Clear();
                map.DropInAssets.Add("data/main.scm", "fixture");
                string warning = "";
                if (!ModPresets.ConfirmSaves(saves, new[] { map }, msg => { warning=msg; return true; }) ||
                    !warning.Contains("Test City") || !warning.Contains("Your existing saves") ||
                    !warning.Contains("empty slot") || File.ReadAllText(slot) != "keep") return 19;
                File.Delete(slot);
                File.WriteAllText("legacy.ini", RaceControl.Preset == null ? "Classic" : "Unrelated variant");
                var settings = RaceControl.SettingsFile(Path.GetFullPath("display"), "legacy.ini");
                if (!File.Exists(settings)) return 22;
                if (File.Exists("edit.txt")) File.WriteAllText(settings, RaceControl.Preset);
                File.WriteAllText("display.txt", File.ReadAllText(settings));
                File.WriteAllText("choice.txt", (RaceControl.Preset ?? "base") + "|" +
                    chosen.Mods.Contains(sunset.Id) + "|" + sunset.Priority);
                if (File.Exists("edit.txt")) {
                    string changed = Path.Combine(Collection.Root, "collection-mod-changes.txt");
                    File.WriteAllText(changed, "# priority\t" + sunset.Id + "\t83\n# complete\n");
                    if (!CollectionModProfile.Commit(Collection.Root, game, mods)) return 12;
                    File.Delete(changed);
                }
            }
            System.IO.File.WriteAllText("profile.txt",
                System.Diagnostics.Process.GetCurrentProcess().Id + "|" + String.Join("|", profile));
            return 0;
        }, action => File.AppendAllText("window.txt", action + "|"));
    }
}
""", encoding="ascii")
            subprocess.run([compiler, "/nologo", "/warnaserror+", "/platform:x64",
                            "/addmodule:Collection.netmodule",
                            "/out:rnc.exe", probe], cwd=root, check=True)
            retail = Path(temp) / "Retail"
            retail.mkdir()
            (retail / "fixture.dat").write_bytes(b"fixture")
            mods = root / "modloader"
            mods.mkdir()
            (root / "engine").mkdir(parents=True, exist_ok=True)
            from tools.open_beta.build import stage_profile_inputs
            stage_profile_inputs(root)
            (root / "engine/Beta-defaults.ini").write_bytes(preset((SOURCE / "profiles/Beta.ini").read_bytes()))
            decoder = root / "engine/Flac.dll"
            decoder.write_bytes(b"inert")
            asi = root / "modloader.asi"
            asi.write_bytes(b"inert")
            layout = (f'<layout player="{digest(root / "rnc.exe")}" decoder="{digest(decoder)}">'
                      f'<file path="runtime/re3/modloader.asi" src="modloader.asi" sha="{digest(asi)}"/></layout>')
            recipe = f'<assets><source path="fixture.dat" sha="{digest(retail / "fixture.dat")}"/></assets>'
            for name, value in (("layout.gz", layout), ("recipes.gz", recipe)):
                (root / "engine" / name).write_bytes(gzip.compress(value.encode()))
            shell = """$ErrorActionPreference='Stop'
$shell = New-Object -ComObject Shell.Application
$dir = $shell.Namespace((Get-Location).Path)
$links = @{}
foreach ($file in Get-ChildItem *.lnk) {
    $link = $dir.ParseName($file.Name).GetLink
    $link.Resolve(1)
    $links[$file.Name] = @($link.Path, $link.Arguments)
}
ConvertTo-Json -InputObject $links -Compress"""
            links = json.loads(subprocess.check_output(
                ["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", shell], cwd=root))
            self.assertEqual(links, {k: [str(root / "rnc.exe"), v] for k, v in LAUNCH.items()})
            profiles = {"--stock": "Clean re3", "--story": "GTA III Beta Story", "--demo": "GTA III Beta"}
            window = root / "window.txt"
            for name in LAUNCH:
                data = (root / name).read_bytes()
                self.assertEqual(int.from_bytes(data[20:24], "little"), 0xE9)
                self.assertEqual(int.from_bytes(data[56:60], "little"), 1)
                self.assertEqual(data.count(r".\rnc.exe".encode("utf-16le")), 2)
            # A bad source must be rejected after the first paint, with a matching close.
            bad = Path(temp) / "missing"
            self.assertEqual(subprocess.call([root / "rnc.exe", "--story", "--test", bad, "verify"],
                                             cwd=temp, timeout=15), 1)
            self.assertEqual(window.read_text(), "5|3|")
            self.assertEqual(subprocess.call([root / "rnc.exe", "--stock", "--test", bad, "prepare"],
                                             cwd=temp, timeout=15), 1)
            self.assertEqual(window.read_text(), "")
            for target, mode in [*links.values(), [str(root / "rnc.exe"), "--stock"]]:
                with subprocess.Popen([target, mode, "--test", retail, "play"], cwd=temp) as parent:
                    self.assertEqual(parent.wait(timeout=15), 0)
                    self.assertEqual(window.read_text(), "0|play|3|" if mode == "--stock" else "4|play|3|")
                    pid, profile = (root / "profile.txt").read_text().split("|", 1)
                    self.assertEqual(int(pid), parent.pid)
                    self.assertEqual(profile, "-modprof|" + profiles[mode])
                    if mode in ("--demo", "--story"):
                        self.assertEqual((root / "interface.txt").read_text(), "e3-hud")
                        (root / "interface.txt").unlink()
                    (root / "profile.txt").unlink()
                    self.assertEqual(subprocess.call([target, mode, "--test", retail, "verify"],
                                                     cwd=temp, timeout=15), 0)
                    self.assertEqual(window.read_text(), "1|play|3|" if mode == "--stock" else "5|play|3|")
                    self.assertEqual((root / "profile.txt").read_text().split("|", 1)[1],
                                     "-modprof|" + profiles[mode] + "|--verify-beta")
                    (root / "profile.txt").unlink()
            self.assertFalse(list((root / ".test").rglob("*.exe")))
            self.assertFalse(list((root / ".test").rglob("*.asi")))
            self.assertFalse((root / "re3betamod.ini").exists())
            self.assertTrue((root / "race-n-chase.ini").exists())
            # Real first launch, discovery, menu commit and next-process readback.
            control = root / "race-n-chase.ini"
            self.assertIn("[OpenBeta.Beta.IncludeMods]", control.read_text())
            self.assertFalse((root / ".test/profiles/Beta.ini").exists())
            # Existing shared choices win on both shortcuts, including HUD off.
            control.write_text(control.read_text().replace("\ne3-hud\n", "\ne3-fonts\n"))
            for mode in ("--demo", "--story"):
                subprocess.run([root / "rnc.exe", mode, "--test", retail, "play"], cwd=temp, timeout=15, check=True)
                self.assertEqual((root / "interface.txt").read_text(), "e3-fonts")
                (root / "interface.txt").unlink()
            folder = mods / "My Sunset/data"
            folder.mkdir(parents=True)
            (folder / "timecyc.dat").write_text("fixture")
            (root / "exercise.txt").touch()
            legacy = root / ".test/profiles/Clean re3"
            legacy.mkdir(parents=True)
            import hashlib
            key = "loose-vehicle-" + hashlib.sha256(b"ROOT/MY SUNSET").hexdigest()[:20]
            (legacy / "enabled-mods.txt").write_text(key + "\n")
            (legacy / "mod-priorities.txt").write_text(key + "=61\n")
            control.write_text(control.read_text() +
                "\n[Preset.City Lights]\n; preserve this\nMy Sunset=72\nAbsent mod=59\n"
                "\n[Preset.Day]\nMy Sunset=0\n")
            def launch(*args, expected=0):
                result = subprocess.call([root / "rnc.exe", *args, "--test", retail, "play"],
                                         cwd=temp, timeout=15)
                self.assertEqual(result, expected, args)
                if expected == 0:
                    return (root / "choice.txt").read_text()
            self.assertEqual(launch(), "base|True|61")
            (root / "edit.txt").touch()
            self.assertEqual(launch("--preset", "City Lights"), "City Lights|True|72")
            (root / "edit.txt").unlink()
            self.assertEqual((root / "display.txt").read_text(), "City Lights")
            self.assertEqual(launch("--preset", "city lights"), "city lights|False|83")
            self.assertEqual((root / "display.txt").read_text(), "City Lights")
            self.assertEqual(launch("--preset", "Day"), "Day|False|0")
            self.assertEqual((root / "display.txt").read_text(), "Classic")
            self.assertEqual(launch(), "base|True|61")
            self.assertEqual((root / "display.txt").read_text(), "Classic")
            for text in ("; preserve this", "Absent mod=59", "My Sunset=off,83", "[Mods]", "My Sunset=61"):
                self.assertIn(text, control.read_text())
            self.assertNotIn("Active=", control.read_text())
            self.assertEqual((legacy / "enabled-mods.txt").read_text(), key + "\n")
            # Follow the player guide with the same folder and a second list.
            control.write_text(control.read_text() + "\n[Preset.Sunset Test]\nMy Sunset=70\n")
            self.assertEqual(launch("--preset", "Sunset Test"), "Sunset Test|True|70")
            control.write_text(control.read_text().replace("My Sunset=70\n", ""))
            self.assertEqual(launch("--preset", "Sunset Test"), "Sunset Test|False|50")
            control.write_text(control.read_text().replace("[Preset.Sunset Test]\n", ""))
            launch("--preset", "Sunset Test", expected=1)
            self.assertEqual(launch(), "base|True|61")
            launch("--preset", "Missing", expected=1)
            launch("--preset", "../Other", expected=1)
            control.write_text(control.read_text() + "\n[Preset.Bad]\nMy Sunset=101\n[Preset.DAY]\n")
            launch("--preset", "Bad", expected=1)
            launch("--preset", "Day", expected=1)
            self.assertEqual(launch(), "base|True|61")
            asi.write_bytes(b"changed")
            self.assertEqual(subprocess.call([root / "rnc.exe", "--stock", "--test", retail, "play"],
                                             cwd=temp, timeout=15), 1)
            self.assertIn("Unverified program file", (root / ".test/error.log").read_text())

    def test_quarantined_input_is_rejected_before_staging(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "missing"
            with self.assertRaisesRegex(ValueError, "Release held"):
                build(path, path, path, path, path)
            with self.assertRaisesRegex(ValueError, "Release held"):
                verify_re3_release(path, "7C11B4F279AEBA6B7AA6D2ADE5625A04D90AC3BB6322F37087CF8008892D65CA")
            self.assertFalse(path.exists())

    @unittest.skipUnless(os.name == "nt", "Windows session locks")
    def test_warm_mount_locks_all_or_none(self):
        from tools.open_beta.build import build_profile_library
        compiler = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            from tools.open_beta.build import stage_profile_inputs
            stage_profile_inputs(root)
            build_profile_library(root, integrated=True, standalone=True)
            probe = root / "MountProbe.cs"
            probe.write_text(r"""
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using GtaCollection;
class MountProbe {
    static void CheckModelBatches(string root) {
        string folder = Path.Combine(root, "batched");
        var source = Directory.CreateDirectory(Path.Combine(root, "model-input")).FullName;
        var models = new List<KeyValuePair<string,string>>();
        var overrides = new List<KeyValuePair<string,string>>();
        for (int i = 0; i < 64; ++i) {
            string name = "mesh" + i + ".dff", path = Path.Combine(source, name);
            File.WriteAllText(path, "base" + i);
            models.Add(new KeyValuePair<string,string>(name, path));
            if (i >= 32) continue;
            string replacement = Path.Combine(source, "override" + name);
            File.WriteAllText(replacement, "override" + i);
            overrides.Add(new KeyValuePair<string,string>(name.ToUpperInvariant(), replacement));
        }
        var handles = new List<FileStream>();
        Action release = () => { foreach (var h in handles) h.Dispose(); handles.Clear(); };
        var mods = new List<Mod>();
        bool hud;
        Func<BetaMount,string,bool> open = (m,key) =>
            m.Open(new Dictionary<string,string>(), mods, mods, root, handles, out hud, key);
        var mount = new BetaMount(folder, root);
        if (open(mount, "v1")) throw new Exception("expected cold model mount");
        mount.StageModels(models, handles);
        mount.StageModels(overrides, handles);
        if (mount.Streams.Count != 64 ||
            !handles.Select(h => h.Name).SequenceEqual(models.Concat(overrides).Select(p => p.Value)))
            throw new Exception("model batch order");
        for (int i = 0; i < models.Count; ++i)
            if (File.ReadAllText(mount.Streams[models[i].Key]) != (i < 32 ? "override" : "base") + i)
                throw new Exception("model priority " + i);
        mount.Complete(false);
        release();
        if (!open(new BetaMount(folder, root), "v1") || handles.Count != 64)
            throw new Exception("warm model inventory");
        release();

        // A changed recipe should reuse matching hard links even when deletion is denied.
        var rebuild = new BetaMount(folder, root);
        if (open(rebuild, "v2")) throw new Exception("stale model mount");
        using (File.OpenRead(mount.Streams[models[63].Key]))
            rebuild.StageModels(overrides.Concat(models.Skip(32)).ToList(), handles);
        if (handles.Count != 64 || rebuild.Streams.Count != 64) throw new Exception("reused models");
        rebuild.Complete(false);
        release();

        var failed = new BetaMount(Path.Combine(root, "failed-batch"), root);
        if (open(failed, "broken")) throw new Exception("unexpected model cache");
        using (File.Open(models[63].Value, FileMode.Open, FileAccess.Read, FileShare.None)) {
            try { failed.StageModels(models, handles); throw new Exception("accepted locked source"); }
            catch (IOException) {}
        }
        if (handles.Count != 0 || failed.Streams.Count != 0) throw new Exception("partial batch");
        foreach (var model in models) using (File.OpenWrite(model.Value)) {}
    }

    static int Main() {
        try { return Verify(); }
        catch (Exception e) { Console.Error.WriteLine(e); return 99; }
    }
    static int Verify() {
        var root = Directory.CreateDirectory(Collection.Root).FullName;
        CheckModelBatches(root);
        var folder = Path.Combine(root, "fixture");
        var handles = new List<FileStream>();
        var mods = new List<Mod>();
        bool hud;
        Func<BetaMount,bool> open = m => m.Open(new Dictionary<string,string>(), mods, mods, root, handles, out hud);
        var mount = new BetaMount(folder, root);
        if (open(mount)) return 1;
        var names = Enumerable.Range(0,128).Select(i => Path.Combine(folder, i+".dat")).ToArray();
        foreach (var name in names) File.WriteAllText(name, "fixture");
        mount.Complete(false);
        // An older launcher can never reuse this mount. Preparing it must not
        // touch files that are locked by another reader, even speculatively.
        string receipt = Path.Combine(folder, ".beta-inputs");
        var saved = File.ReadAllLines(receipt);
        if (!saved[0].StartsWith(typeof(BetaMount).Module.ModuleVersionId.ToString("N") + ":")) return 21;
        File.WriteAllLines(receipt, new[] {"old-build"}.Concat(saved.Skip(1)));
        var outdated = new BetaMount(folder, root);
        using (File.Open(names[64], FileMode.Open, FileAccess.Read, FileShare.None))
        using (var pending = outdated.BeginInventory(mods))
            if (pending.Take(saved, saved[0], handles) || handles.Count != 0) return 22;
        File.WriteAllLines(receipt, saved);
        using (File.Open(names[64], FileMode.Open, FileAccess.Read, FileShare.None)) {
            try { open(new BetaMount(folder, root)); return 2; }
            catch (IOException) {}
            if (handles.Count != 0) return 3;
        }
        foreach (var name in names) using (File.OpenWrite(name)) {}
        var abandoned = new BetaMount(folder, root);
        using (abandoned.BeginInventory()) {}
        foreach (var name in names) using (File.OpenWrite(name)) {}
        var prepared = new BetaMount(folder, root);
        using (prepared.BeginInventory(mods))
            if (!open(prepared) || handles.Count != names.Length) return 4;
        foreach (var name in names) {
            try { using (File.OpenWrite(name)) return 5; }
            catch (IOException) {}
        }
        foreach (var handle in handles) handle.Dispose();
        handles.Clear();
        File.AppendAllText(names[0], "edited");
        if (open(new BetaMount(folder, root)) || handles.Count != 0) return 6;
        var assets = Directory.CreateDirectory(Path.Combine(root, "assets")).FullName;
        var nested = Directory.CreateDirectory(Path.Combine(assets, "nested")).FullName;
        var input = Path.Combine(nested, "overlay.dat");
        File.WriteAllText(input, "asset");
        mods.Add(new Mod { Id="asset", AssetRoot=assets });
        mods.Add(new Mod { Id="loose", DropInAssets=new Dictionary<string,string> { {"overlay.dat", input} } });
        mount = new BetaMount(folder, root);
        if (open(mount)) return 7;
        mount.Complete(false);
        if (!open(new BetaMount(folder, root))) return 8;
        File.AppendAllText(input, "changed");
        if (open(new BetaMount(folder, root))) return 9;
        mount = new BetaMount(folder, root);
        if (open(mount)) return 10;
        mount.Complete(false);
        mods.Reverse();
        if (open(new BetaMount(folder, root))) return 11;
        // In-place Classic must leave verified modules untouched, including
        // the standby provider. A same-size edit with restored mtime is stale.
        var vendor = Directory.CreateDirectory(Path.Combine(root, "fixture-mod/native")).FullName;
        string pixel = Path.Combine(vendor, "PixelGFX.val");
        string plugin = Path.Combine(vendor, "plugin.dll");
        File.WriteAllText(pixel, "pixel");
        File.WriteAllText(plugin, "plugin");
        const string key = @"modloader\.data\plugins\gta3\plugin.dll";
        var files = new Dictionary<string,string> { {key, plugin} };
        Action stage = () => {
            Collection.StageClassicPlugins(root, files);
            PixelGfx.StageModule(Path.GetDirectoryName(vendor), root, true);
        };
        stage();
        string stagedPixel = Path.Combine(root, @"modloader\valkyrie-pixelgfx\gta2k-pixelgfx.val");
        string stagedPlugin = Path.Combine(root, key);
        using (File.OpenRead(stagedPixel))
        using (File.OpenRead(stagedPlugin)) stage();
        File.WriteAllText(stagedPixel, "stale");
        File.WriteAllText(stagedPlugin, "broken");
        File.SetLastWriteTimeUtc(stagedPixel, File.GetLastWriteTimeUtc(pixel));
        File.SetLastWriteTimeUtc(stagedPlugin, File.GetLastWriteTimeUtc(plugin));
        stage();
        if (File.ReadAllText(stagedPixel) != "pixel" || File.ReadAllText(stagedPlugin) != "plugin") return 12;
        File.WriteAllText(plugin, "update");
        File.Delete(stagedPixel);
        stage();
        if (File.ReadAllText(stagedPlugin) != "update" || File.ReadAllText(stagedPixel) != "pixel") return 13;
        return 0;
    }
}
""", encoding="ascii")
            subprocess.run([compiler, "/nologo", "/warnaserror+", "/platform:x64",
                            "/addmodule:Collection.netmodule", probe], cwd=root, check=True)
            subprocess.run([probe.with_suffix(".exe"), "--test", "fixture", "verify"], cwd=root,
                           check=True, timeout=15, creationflags=subprocess.CREATE_NO_WINDOW)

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
