"""Black-box Windows updater tests with synthetic payloads. No game process is started."""
from pathlib import Path
import base64
import gzip
import hashlib
import json
import os
import struct
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET
import zipfile

from tools.open_beta.build import scan_defender

ROOT = Path(__file__).resolve().parents[1]
LEGACY_SETTINGS = "modloader/Vehicle Dynamics/VehicleDynamics.ini"
LEGACY_PROVIDER = "modloader/Vehicle Dynamics/VehicleDynamics.asi"
RETIRED_SETTINGS = "userfiles/retired/VehicleDynamics.ini"
CSC = Path(os.environ.get("SystemRoot", "C:/Windows")) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
CLI = r'''
using System;
using System.IO;
using RaceNChase.Updater;
class Probe {
    static int Main(string[] args) {
        try {
            if (args[0] == "compare") {
                Console.WriteLine(UpdateEngine.MatchesRelease(args[1], Path.ChangeExtension(args[2], ".manifest.json")));
                return 0;
            }
            if (args[0] == "empty") {
                Console.WriteLine(UpdateEngine.EmptyFolder(args[3]));
                return 0;
            }
            int last = -1;
            Action<string,int> progress = (text,value) => {
                if (value < last || value > 100 || value < 0 || text.Length == 0) throw new Exception("Invalid progress");
                if (text.Contains("new copy") || (text.EndsWith("complete") && value != 100))
                    throw new Exception("Misleading progress");
                foreach (string temp in Directory.EnumerateDirectories(Path.GetDirectoryName(args[1]), ".rnc-*")) {
                    if (File.Exists(Path.Combine(temp, "re3.exe")) || File.Exists(Path.Combine(temp, "rnc.exe")))
                        throw new Exception("Player was placed beside a temporary layout");
                    if (!args[0].StartsWith("fresh") &&
                        (File.Exists(Path.Combine(temp, "OpenAL32.dll")) ||
                         File.Exists(Path.Combine(temp, "userfiles/story/dam-dialogue.dat")) ||
                         File.Exists(Path.Combine(temp, "userfiles/classic/GTA3sf1.b")) ||
                         File.Exists(Path.Combine(temp, "modloader/Loose/Car.txd"))))
                        throw new Exception("Unchanged or personal files were duplicated");
                }
                last = value;
                if (args[0] == "abort" && text.StartsWith("Preparing")) throw new IOException("Injected interruption");
                if (args[0] == "inplace-abort" && value == 98) throw new IOException("Injected commit failure");
                if (args[0] == "inplace-edit" && value == 98) {
                    File.WriteAllText(Path.Combine(args[1], "modloader/City/New.dff"), "my new asset");
                    File.WriteAllText(Path.Combine(args[1], "race-n-chase.ini"), "my new settings");
                    throw new IOException("Injected commit failure");
                }
                if (args[0] == "inplace-missing" && value == 91)
                    File.Delete(Path.Combine(args[1], "modloader/City/Building.dff"));
                if (args[0] == "inplace-controls" && value == 91)
                    File.WriteAllText(Path.Combine(args[1], "race-n-chase.ini"), "new settings");
                if (args[0] == "fresh-race" && value == 95)
                    File.WriteAllText(Path.Combine(args[3], "keep.txt"), "mine");
                if (args[0] == "fresh-edit" && value == 99) {
                    File.WriteAllText(Path.Combine(args[3], "race-n-chase.ini"), "mine");
                    Directory.CreateDirectory(Path.Combine(args[3], "engine", "personal"));
                }
                if (args[0] == "fresh-abort" && value == 99) throw new IOException("Injected commit failure");
            };
            if (args[0].StartsWith("fresh")) {
                UpdateEngine.InstallFresh(args[3], args[2], progress);
                return last == 100 ? 0 : 6;
            }
            var plan = UpdateEngine.Inspect(args[1],args[2],progress);
            if (last != 100 || plan.FileCount < 1 || plan.PackageHash.Length != 64) return 7;
            Console.WriteLine(plan.Summary);
            foreach (var warning in plan.Warnings) Console.WriteLine(warning);
            if (args[0] != "inspect") {
                if (args[0] == "changed") File.AppendAllText(Path.Combine(args[1],"re3.ini"),"modified");
                if (args[0] == "swap") File.AppendAllText(args[2],"modified");
                if (args[0] == "newsave") File.WriteAllText(Path.Combine(args[1],"userfiles/story/GTA3sf2.b"),"save");
                if (args[0] == "inplace-dialogue")
                    File.WriteAllText(Path.Combine(args[1],"userfiles/story/dam-dialogue.dat"),"new dialogue");
                last = -1;
                UpdateEngine.InstallInPlace(plan,progress,args[4]);
            }
            return last == 100 ? 0 : 6;
        } catch(Exception e) { Console.WriteLine(e.Message); return 2; }
    }
}
'''


def digest(data):
    return hashlib.sha256(data).hexdigest()


def xml(tree):
    return gzip.compress(ET.tostring(tree), mtime=0)


def shortcut(arg, player="re3.exe"):
    data = bytearray(78)
    struct.pack_into("<I", data, 0, 76)
    beta = player == "rnc.exe" and arg != "--stock"
    struct.pack_into("<I", data, 20, 0xE9 if beta else 0xA9)
    struct.pack_into("<I", data, 56, int(beta))
    target = ".\\" + player
    for field in ((target, arg, target) if beta else (target, arg)):
        data += struct.pack("<H", len(field)) + field.encode("utf-16le")
    return bytes(data) + bytes(4)


def rename_player(files):
    files["rnc.exe"] = files.pop("re3.exe")
    files["GTA III Beta.lnk"] = shortcut("--story", "rnc.exe")
    files["Demo.lnk"] = shortcut("--demo", "rnc.exe")
    files["cleo/.config/manifest.json"] = b'{"host":"re3"}\n'


def fixture(legacy=False):
    files = {
        "re3.exe": b"synthetic new engine", "re3.pdb": b"symbols",
        "race-n-chase.ini": b"; New header\n[Game]\nDataPath=\nSkipStartupVideos=1\n[Features]\nNewOption=1\n",
        "OpenAL32.dll": b"audio", "libmpg123-0.dll": b"decoder", "modloader.asi": b"loader",
        "engine/Flac.dll": b"test flac", "engine/recipes.gz": xml(ET.Element("assets")),
        "engine/Beta-defaults.ini": b"; new defaults", "cleo_redux64.asi": b"runtime",
        "bass64.dll": b"library", "cleo/tsconfig.json": b"{}", "GTA III Beta.lnk": shortcut("--story"),
        "Demo.lnk": shortcut("--demo"), "modloader/City/Building.dff": b"repacked",
        "modloader/Lighting/New.asi": b"new optional plugin",
        "modloader/Scene Skip/SceneSkip.asi": b"scene skip provider",
    }
    layout = ET.Element("layout", player=digest(files["re3.exe"]), symbols=digest(files["re3.pdb"]),
                        decoder=digest(files["engine/Flac.dll"]))
    ET.SubElement(layout, "mod", name="City")
    ET.SubElement(layout, "file", path="modloader/Beta/Building.dff", src="modloader/City/Building.dff",
                  sha=digest(files["modloader/City/Building.dff"]))
    ET.SubElement(layout, "native", path="modloader/Lighting/New.asi", id="lighting",
                  sha=digest(files["modloader/Lighting/New.asi"]))
    ET.SubElement(layout, "native", path="modloader/Scene Skip/SceneSkip.asi", id="beta-scene-skip",
                  sha=digest(files["modloader/Scene Skip/SceneSkip.asi"]))
    if legacy:
        files[LEGACY_SETTINGS] = b"default"
        files[LEGACY_PROVIDER] = b"vehicle provider"
        ET.SubElement(layout, "native", path=LEGACY_PROVIDER, id="vehicle-dynamics",
                      sha=digest(files[LEGACY_PROVIDER]))
    registration = b'<mod id="lighting" />'
    ET.SubElement(layout, "metadata", path="modloader/Beta/Lighting/mod.xml",
                  sha=digest(registration)).text = base64.b64encode(registration).decode()
    files["engine/layout.gz"] = xml(layout)
    return files


@unittest.skipUnless(os.name == "nt" and CSC.is_file(), "Requires Windows .NET Framework")
class UpdateEngineTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temp.cleanup)
        cls.folder = Path(cls.temp.name)
        cls.app = cls.folder / "probe.exe"
        (cls.folder / "Probe.cs").write_text(CLI, encoding="utf-8")
        subprocess.run([CSC, "/nologo", "/target:exe", "/platform:x64",
                        "/r:System.IO.Compression.dll", "/r:System.IO.Compression.FileSystem.dll",
                        "/r:System.Web.Extensions.dll", "/r:System.Xml.Linq.dll",
                        "/out:probe.exe", ROOT / "updater/UpdateEngine.cs", "Probe.cs"],
                       check=True, cwd=cls.folder, creationflags=subprocess.CREATE_NO_WINDOW)
        scan_defender(cls.folder)

    def setUp(self):
        tree = tempfile.TemporaryDirectory(dir=self.folder)
        self.addCleanup(tree.cleanup)
        self.root = Path(tree.name)
        self.old = self.root / "Existing"
        self.new = self.root / "New"
        self.package = self.root / "release.zip"
        self.files = fixture()
        layout = ET.Element("layout", player=digest(b"original"))
        ET.SubElement(layout, "mod", name="Retired")
        ET.SubElement(layout, "file", path="modloader/Beta/Legacy/mod.xml", src="modloader/Legacy/mod.xml",
                      sha=digest(b"<mod />"))
        ET.SubElement(layout, "mod", name="City")
        self.save = b"; Original\n[Game]\nDataPath=C:\\GTA\n[Preset.Rain]\nNight=83\n[OpenBeta.Beta.IncludeMods]\n"
        self.before = {
            "re3.exe": b"original", "race-n-chase.ini": self.save, "re3.ini": b"settings",
            "modloader/.data/layout.gz": xml(layout), "modloader/Retired/Old.dff": b"old",
            "modloader/City/Building.dff": b"building", "modloader/Loose/Car.txd": b"custom",
            "modloader/Legacy/mod.xml": b"<mod />", "modloader/Loose/mod.xml": b"<custom />",
            "modloader/Loose/settings.ini": b"preset=2",
            "modloader/Native/Private.asi": b"old binary", "cleo/Run.js": b"// local",
            "cleo/cleo_plugins/old.dll": b"old code", "cleo/tsconfig.json": b"old config",
            "userfiles/classic/GTA3sf1.b": b"classic", "userfiles/story/GTA3sf3.b": b"story",
            "userfiles/story/GTA3sf3.b.darkel": b"sidecar", "userfiles/story/dam-dialogue.dat": b"local dialogue",
            "userfiles/demo/GTA3sf5.b": b"demo", "userfiles/story/dxvk-cache/old.bin": b"cache"
        }
        for path, data in self.before.items():
            dest = self.old / path
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)

    def pack(self):
        with zipfile.ZipFile(self.package, "w", zipfile.ZIP_DEFLATED) as z:
            for name, data in self.files.items():
                z.writestr(name, data)
        self.package.with_suffix(".zip.sha256").write_text(digest(self.package.read_bytes()) + "  release.zip\n")
        self.package.with_suffix(".manifest.json").write_text(json.dumps({k: digest(v) for k,v in self.files.items()}))

    def probe(self, mode="inspect", failure=None, *, cwd=None, recovery=False):
        result = subprocess.run([self.app, mode, self.old, self.package, self.new, getattr(self, "base", "")],
            capture_output=True, text=True, timeout=180, creationflags=subprocess.CREATE_NO_WINDOW, cwd=cwd)
        self.assertEqual(result.returncode, 2 if failure else 0, result.stdout + result.stderr)
        if failure:
            self.assertIn(failure, result.stdout)
        if recovery:
            folders = list(self.root.glob(".rnc-*"))
            self.assertEqual(len(folders), 1)
            self.assertTrue(folders[0].name.startswith(".rnc-rollback-"))
            self.assertIn(str(folders[0]), result.stdout)
        else:
            self.assertFalse(list(self.root.glob(".rnc-*")))
        return result.stdout

    def installed_release(self, mods_only=False, retired=None, legacy=False):
        # An independently authenticated old inventory, then local play changes.
        original = fixture(legacy=True) if legacy else dict(self.files)
        original["modloader/City/Building.dff"] = b"previous building"
        original["modloader/City/Removed.dff"] = b"retired asset"
        if retired:
            original.update(retired)
            layout = ET.fromstring(gzip.decompress(original["engine/layout.gz"]))
            ET.SubElement(layout, "mod", name="PixelGFX")
            for path, data in retired.items():
                if path.endswith("ProjectedShadows.asi"):
                    ET.SubElement(layout, "native", path=path, id="pixelgfx", sha=digest(data))
                else:
                    target = "native/PixelGFX.val" if path.endswith(".asi") else "PixelGFX.ini"
                    ET.SubElement(layout, "file", path="modloader/shared/PixelGFX/" + target,
                                  src=path, sha=digest(data))
            original["engine/layout.gz"] = xml(layout)
        if not mods_only:
            original["race-n-chase.ini"] = b"[Game]\nDataPath=\n"
            original["re3.exe"] = b"original"
            original["engine/layout.gz"] = self.before["modloader/.data/layout.gz"]
        self.files["modloader/City/New.dff"] = b"new asset"
        self.files["modloader/City/details/Window.dff"] = b"new file in a new folder"
        def inventory(items):
            return json.dumps({k: digest(v) for k, v in items.items()}).encode()
        original["engine/manifest.json"] = inventory(original)
        self.files["engine/manifest.json"] = inventory(self.files)
        self.base = digest(original["engine/manifest.json"])
        original.update({"race-n-chase.ini": self.save,
                         "Demo.lnk": b"resolved link", "modloader/City/My.dff": b"local"})
        for key, data in original.items():
            path = self.old / key
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        app = self.old / "Race-n-Chase-Updater.exe"
        app.write_bytes(self.app.read_bytes())
        self.app = app
        self.pack()

    def snapshot(self):
        return {p.relative_to(self.old).as_posix(): p.read_bytes() for p in self.old.rglob("*") if p.is_file()}

    def fresh_package(self):
        self.files.pop("engine/manifest.json", None)
        self.files["engine/manifest.json"] = json.dumps({k: digest(v) for k, v in self.files.items()}).encode()
        self.pack()

    def test_rnc_fresh_install_and_rollback(self):
        rename_player(self.files)
        self.fresh_package()
        self.new.mkdir()
        self.probe("fresh-abort", "Injected commit failure")
        self.assertFalse(any(self.new.iterdir()))
        self.probe("fresh")
        self.assertEqual({p.relative_to(self.new).as_posix(): p.read_bytes()
                          for p in self.new.rglob("*") if p.is_file()}, self.files)

    def test_upgrade_refreshes_resolved_shortcut_and_rolls_back_both_player_and_links(self):
        self.installed_release()
        rename_player(self.files)
        self.fresh_package()
        host = self.old / "cleo/.config/manifest.json"
        host.parent.mkdir()
        host.write_bytes(self.files["cleo/.config/manifest.json"])
        identity = host.stat().st_ino
        # Reproduce the old game's icon refresh without executing the target.
        (self.old / "Demo.lnk").unlink()
        subprocess.run(["powershell", "-NoProfile", "-NonInteractive", "-Command", r"""
            $ErrorActionPreference = 'Stop'
            $shell = New-Object -ComObject WScript.Shell
            $exe = (Resolve-Path .\re3.exe).Path
            $link = $shell.CreateShortcut((Join-Path $PWD 'Demo.lnk'))
            $link.TargetPath = $exe
            $link.IconLocation = $exe + ',0'
            $link.Arguments = '--demo'
            $link.Save()
        """], cwd=self.old, check=True, creationflags=subprocess.CREATE_NO_WINDOW)
        before = self.snapshot()
        self.probe("inplace-abort", "Injected commit failure")
        self.assertEqual(self.snapshot(), before)
        self.probe("inplace")
        self.assertFalse((self.old / "re3.exe").exists())
        self.assertEqual(host.stat().st_ino, identity)
        for key in ("rnc.exe", "Demo.lnk", "GTA III Beta.lnk", "re3.pdb", "cleo/.config/manifest.json"):
            self.assertEqual((self.old / key).read_bytes(), self.files[key])
        for key in ("userfiles/classic/GTA3sf1.b", "userfiles/demo/GTA3sf5.b", "userfiles/story/GTA3sf3.b",
                    "modloader/Loose/Car.txd", "re3.ini"):
            self.assertEqual((self.old / key).read_bytes(), before[key])
        self.assertIn(b"Night=83", (self.old / "race-n-chase.ini").read_bytes())
        self.assertIn("True", self.probe("compare"))

    def test_upgrade_rejects_conflicting_files(self):
        self.installed_release()
        rename_player(self.files)
        self.fresh_package()
        for key, error in (("rnc.exe", "exactly one game executable"), ("Demo.lnk", "Locally modified"),
                           ("cleo/.config/manifest.json", "conflicts with this release")):
            with self.subTest(key=key):
                path = self.old / key
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"personal")
                before = self.snapshot()
                self.probe("inplace", error)
                self.assertEqual(self.snapshot(), before)
                path.unlink()

    def test_rnc_requires_one_player_and_matching_shortcuts(self):
        rename_player(self.files)
        self.files["re3.exe"] = self.files["rnc.exe"]
        self.pack()
        self.probe(failure="exactly one game executable")
        del self.files["re3.exe"]
        link = self.files["Demo.lnk"]
        for incorrect, error in (
                (shortcut("--demo"), "portable game shortcut"),
                (link[:56] + bytes(4) + link[60:], "portable game shortcut"),
                (shortcut("--story", "rnc.exe"), "unexpected program or profile"),
                (link[:-22] + r".\re3.exe".encode("utf-16le") + bytes(4), "unexpected program or profile")):
            self.files["Demo.lnk"] = incorrect
            self.pack()
            self.probe(failure=error)

    def test_fresh_install_requires_an_existing_empty_local_folder(self):
        self.fresh_package()
        self.assertEqual(self.probe("empty").strip(), "False")
        self.probe("fresh", "existing empty folder")
        self.assertFalse(self.new.exists())
        self.new.mkdir()
        (self.new / "empty directory").mkdir()
        self.assertEqual(self.probe("empty").strip(), "False")
        self.probe("fresh", "existing empty folder")
        self.assertEqual(list(self.new.iterdir()), [self.new / "empty directory"])
        self.new = self.old
        before = self.snapshot()
        self.probe("fresh", "existing empty folder")
        self.assertEqual(self.snapshot(), before)
        for path in (self.package, Path("relative"), Path(self.root.anchor)):
            self.new = path
            self.assertEqual(self.probe("empty").strip(), "False")

    def test_empty_folder_under_original_game_is_not_a_fresh_destination(self):
        retail = self.root / "Grand Theft Auto 3"
        (retail / "data").mkdir(parents=True)
        (retail / "models").mkdir()
        (retail / "gta3.exe").write_bytes(b"fixture")
        self.new = retail / "Mods" / "Open Beta"
        self.new.mkdir(parents=True)
        self.fresh_package()
        self.assertEqual(self.probe("empty").strip(), "True")
        self.probe("fresh", "outside GTA III")
        (retail / "gta3.exe").unlink()
        for name in ("gta3.dir", "gta3.img"):
            (retail / "models" / name).write_bytes(b"fixture")
        self.probe("fresh", "outside GTA III")
        self.assertFalse(any(self.new.iterdir()))
        self.assertEqual(list(self.new.parent.iterdir()), [self.new])

    def test_fresh_install_preserves_selected_directory_and_installs_only_package(self):
        self.fresh_package()
        before = self.snapshot()
        self.new.mkdir()
        identity = self.new.stat().st_ino
        self.assertEqual(self.probe("empty").strip(), "True")
        self.probe("fresh")
        self.assertEqual(self.new.stat().st_ino, identity)
        self.assertEqual({p.relative_to(self.new).as_posix(): p.read_bytes()
                          for p in self.new.rglob("*") if p.is_file()}, self.files)
        self.assertEqual(self.snapshot(), before)
        self.assertEqual({p for p in self.root.iterdir() if p.is_dir()}, {self.old, self.new})

    def test_fresh_install_rejects_missing_or_mismatched_inventory_and_corrupt_zip(self):
        self.new.mkdir()
        self.pack()
        self.probe("fresh", "requires a release inventory")
        self.files["engine/manifest.json"] = json.dumps({"re3.exe": "0" * 64}).encode()
        self.pack()
        self.probe("fresh", "embedded inventory differs")
        self.package.write_bytes(b"damaged")
        self.probe("fresh", "checksum")
        self.assertEqual(list(self.new.iterdir()), [])

    def test_fresh_install_rechecks_destination_and_rolls_back_only_its_own_files(self):
        self.fresh_package()
        self.new.mkdir()
        self.probe("fresh-abort", "Injected commit failure")
        self.assertEqual(list(self.new.iterdir()), [])
        self.probe("fresh-race", "no longer empty")
        self.assertEqual(list(self.new.iterdir()), [self.new / "keep.txt"])
        self.assertEqual((self.new / "keep.txt").read_bytes(), b"mine")
        self.new = self.root / "Another empty folder"
        self.new.mkdir()
        self.probe("fresh-edit", "changed during installation")
        self.assertEqual({p.relative_to(self.new).as_posix() for p in self.new.rglob("*")},
                         {"race-n-chase.ini", "engine", "engine/personal"})
        self.assertEqual((self.new / "race-n-chase.ini").read_bytes(), b"mine")

    def test_inplace_update_and_commit_rollback(self):
        self.installed_release()
        before = self.snapshot()
        directories = {p for p in self.old.rglob("*") if p.is_dir()}
        self.probe("inplace-abort", "Injected commit failure")
        self.assertEqual(self.snapshot(), before)
        self.assertEqual({p for p in self.old.rglob("*") if p.is_dir()}, directories)
        self.probe("inplace")
        after = self.snapshot()
        self.assertNotIn("modloader/City/Removed.dff", after)
        for key, data in self.files.items():
            if key == "race-n-chase.ini":
                self.assertIn(b"Night=83", after[key])
                self.assertIn(b"NewOption=1", after[key])
            elif key == "Demo.lnk":
                self.assertEqual(after[key], before[key])
            else:
                self.assertEqual(after[key], data, key)
        for key in before.keys() - self.files.keys() - {"modloader/City/Removed.dff"}:
            self.assertEqual(after[key], before[key], key)

    def test_inplace_rollback_keeps_concurrent_edits_and_restores_unaffected_files(self):
        self.installed_release()
        expected = self.snapshot()
        self.probe("inplace-edit", "Rollback", recovery=True)
        recovery, = self.root.glob(".rnc-rollback-*")
        self.assertEqual({p.relative_to(recovery).as_posix(): p.read_bytes()
                          for p in recovery.rglob("*") if p.is_file()},
                         {"race-n-chase.ini": self.save})
        expected["race-n-chase.ini"] = b"my new settings"
        expected["modloader/City/New.dff"] = b"my new asset"
        self.assertEqual(self.snapshot(), expected)

    def test_inplace_stops_if_verified_release_file_disappears_or_dialogue_changes(self):
        self.installed_release()
        expected = self.snapshot()
        self.probe("inplace-dialogue", "settings or saves changed")
        expected["userfiles/story/dam-dialogue.dat"] = b"new dialogue"
        self.assertEqual(self.snapshot(), expected)
        self.probe("inplace-missing", "missing")
        del expected["modloader/City/Building.dff"]
        self.assertEqual(self.snapshot(), expected)

    def test_inplace_keeps_settings_created_after_inspection(self):
        self.installed_release()
        (self.old / "race-n-chase.ini").unlink()
        expected = self.snapshot()
        self.probe("inplace-controls", "settings changed")
        expected["race-n-chase.ini"] = b"new settings"
        self.assertEqual(self.snapshot(), expected)

    def test_running_player_check_uses_executable_folder_not_working_directory(self):
        self.pack()
        # Only the console probe runs. Its executable name exercises the process guard.
        probe = self.app.read_bytes()
        for name in ("re3.exe", "rnc.exe"):
            self.app = self.root / name
            self.app.write_bytes(probe)
            self.probe(cwd=self.old)
            self.app = self.old / name
            before = self.snapshot()
            self.app.write_bytes(probe)
            self.probe(failure="Close the game", cwd=self.root)
            self.assertEqual(self.app.read_bytes(), probe)
            if name in before:
                self.app.write_bytes(before[name])
            else:
                self.app.unlink()
            self.assertEqual(self.snapshot(), before)

    def check_legacy_retirement(self, custom, collision=False):
        self.installed_release(mods_only=True, legacy=True)
        if custom:
            (self.old / LEGACY_SETTINGS).write_bytes(b"my tuning")
        if collision:
            previous = self.old / RETIRED_SETTINGS
            previous.parent.mkdir(parents=True, exist_ok=True)
            previous.write_bytes(b"previous tuning")
        before = self.snapshot()
        self.probe("inplace-abort", "Injected commit failure")
        self.assertEqual(self.snapshot(), before)
        self.probe("inplace")
        self.assertFalse((self.old / LEGACY_PROVIDER).exists())
        self.assertFalse((self.old / LEGACY_SETTINGS).exists())
        if custom:
            saved = self.old / RETIRED_SETTINGS
            if collision:
                self.assertEqual(saved.read_bytes(), b"previous tuning")
                saved = saved.with_name("VehicleDynamics-2.ini")
            self.assertEqual(saved.read_bytes(), b"my tuning")
        else:
            self.assertFalse((self.old / RETIRED_SETTINGS).exists())
        inventory = json.loads((self.old / "engine/manifest.json").read_bytes())
        self.assertNotIn(LEGACY_PROVIDER, inventory)
        self.assertNotIn(LEGACY_SETTINGS, inventory)

    def test_retired_vehicle_provider_keeps_custom_tuning(self):
        self.check_legacy_retirement(custom=True)

    def test_retired_vehicle_provider_removes_default_tuning(self):
        self.check_legacy_retirement(custom=False)

    def test_retired_vehicle_settings_never_overwrite_an_earlier_copy(self):
        self.check_legacy_retirement(custom=True, collision=True)

    def test_withdrawn_provider_retirement_only_removes_owned_files(self):
        prefix = "modloader/PixelGFX/"
        retired = {prefix + name: name.encode() for name in
                   ("PixelGFX.asi", "ProjectedShadows.asi", "PixelGFX.ini")}
        self.installed_release(mods_only=True, retired=retired)
        (self.old / prefix / "User.ini").write_bytes(b"personal")
        for key in retired:
            with self.subTest(key=key):
                (self.old / key).write_bytes(b"locally modified")
                before = self.snapshot()
                self.probe("inplace", "Locally modified release file")
                self.assertEqual(self.snapshot(), before)
                (self.old / key).write_bytes(retired[key])
        before = self.snapshot()
        self.probe("inplace-abort", "Injected commit failure")
        self.assertEqual(self.snapshot(), before)
        self.assertNotIn("PixelGFX", self.probe("inplace"))
        after = self.snapshot()
        self.assertEqual(before.keys() - after.keys(), set(retired) | {"modloader/City/Removed.dff"})
        for key in before.keys() & after.keys():
            if key not in {"modloader/City/Building.dff", "engine/layout.gz", "engine/manifest.json"}:
                self.assertEqual(after[key], before[key], key)

    def test_inplace_rejects_untrusted_inventory_and_custom_collision(self):
        self.installed_release()
        trusted = self.base
        self.base = "0" * 64
        self.probe("inplace", "inventory changed")
        self.base = trusted
        (self.old / "modloader/City/New.dff").write_bytes(b"personal")
        before = self.snapshot()
        self.probe("inplace", "local file conflicts")
        self.assertEqual(self.snapshot(), before)

    def test_inplace_mod_patch_keeps_original_player_and_controls(self):
        self.installed_release(mods_only=True)
        player = self.old / "re3.exe"
        identity = player.stat().st_ino
        self.probe("inplace")
        self.assertEqual(player.stat().st_ino, identity)
        self.assertEqual((self.old / "race-n-chase.ini").read_bytes(), self.save)
        self.assertEqual((self.old / "modloader/City/Building.dff").read_bytes(), b"repacked")

    def test_full_update_keeps_personal_files_and_profile_settings_in_place(self):
        self.installed_release()
        identity = self.old.stat().st_ino
        output = self.probe("inplace")
        self.assertNotIn("Retired", output)
        self.assertNotIn("retired or moved", output)
        self.assertIn("Native", output)
        self.assertEqual(self.old.stat().st_ino, identity)
        self.assertEqual({p for p in self.root.iterdir() if p.is_dir()}, {self.old})
        for path in ("userfiles/classic/GTA3sf1.b", "userfiles/story/GTA3sf3.b", "userfiles/story/GTA3sf3.b.darkel",
                     "userfiles/story/dam-dialogue.dat", "userfiles/demo/GTA3sf5.b",
                     "modloader/Loose/Car.txd", "modloader/Loose/mod.xml", "modloader/Loose/settings.ini",
                     "re3.ini", "cleo/Run.js", "modloader/Retired/Old.dff", "modloader/Legacy/mod.xml",
                     "modloader/Native/Private.asi", "cleo/cleo_plugins/old.dll", "userfiles/story/dxvk-cache/old.bin"):
            self.assertEqual((self.old / path).read_bytes(), self.before[path], path)
        control = (self.old / "race-n-chase.ini").read_text()
        self.assertTrue(control.startswith("; New header\n"))
        self.assertIn("[Preset.Rain]\nNight=83\n", control)
        self.assertIn("[OpenBeta.Beta.IncludeMods]\n", control)
        self.assertIn("SkipStartupVideos=1", control)
        self.assertIn("DataPath=C:\\GTA", control)
        self.assertIn("NewOption=1", control)

    def test_damaged_and_mismatched_release(self):
        self.pack()
        with self.package.open("ab") as f:
            f.write(b"damage")
        self.probe(failure="checksum")
        self.pack()
        manifest = self.package.with_suffix(".manifest.json")
        manifest.write_text(manifest.read_text().replace(digest(b"symbols"), "0"*64))
        self.probe(failure="did not match")
        self.files["GTA III Beta.lnk"] = shortcut("--demo")
        self.pack()
        self.probe(failure="unexpected program or profile")
        for changed in ("re3.exe", "re3.pdb", "modloader/Lighting/New.asi", "modloader/City/Building.dff"):
            with self.subTest(changed=changed):
                self.files = fixture()
                self.files[changed] = b"wrong version"
                self.pack()
                self.probe(failure="different releases")

    def test_refuses_test_target_even_with_matching_hashes(self):
        layout = ET.fromstring(gzip.decompress(self.files["engine/layout.gz"]))
        layout.set("target", "qa")
        self.files["engine/layout.gz"] = xml(layout)
        self.pack()
        self.probe(failure="not a player build")

    def test_pre_redux_package(self):
        layout = ET.fromstring(gzip.decompress(self.files["engine/layout.gz"]))
        del layout.attrib["symbols"]
        self.files["engine/layout.gz"] = xml(layout)
        for key in ("cleo_redux64.asi", "re3.pdb", "bass64.dll", "cleo/tsconfig.json"):
            del self.files[key]
        self.files["GTA III Beta Demo.lnk"] = self.files.pop("Demo.lnk")
        self.pack()
        self.assertIn("Review this CLEO file", self.probe())

    def test_rejects_unreleased_profiles_and_motion_data(self):
        for key, data in (("GTA III Forever.lnk", shortcut("--forever")),
                          ("modloader/Player Motion/player.hpm", b"private")):
            with self.subTest(key=key):
                self.files[key] = data
                self.pack()
                self.probe(failure="Unrecognized release file")
                del self.files[key]

    def test_incoming_release_requires_mod_payloads(self):
        for name, data, message in (
            ("modloader/Lighting/mod.XML", b"<mod />", "obsolete loose XML"),
            ("modloader/Empty/mod.xml", b"<mod />", "obsolete loose XML"),
            ("modloader/City/test.txd.patch", b"bytes", "Obsolete release file"),
            ("modloader/.data/config.ini", b"legacy", "Obsolete release file"),
            ("engine/packs/Legacy.xml", b"<pack />", "obsolete loose XML"),
            ("modloader/Empty/Read Me.txt", b"notes", "Missing mod implementation"),
            ("modloader/Empty/settings.ini", b"enabled=1", "Missing mod implementation"),
            ("modloader/Empty/sub/config.cfg", b"enabled=1", "Missing mod implementation"),
            ("modloader/Empty/blank.dff", b"", "Missing mod implementation"),
            ("modloader/Lighting/Extra.asi", b"unlisted", "Unregistered or empty"),
        ):
            with self.subTest(name=name):
                self.files = fixture()
                self.files[name] = data
                self.pack()
                self.probe(failure=message)
                self.assertFalse(self.new.exists())

    def test_import_library_and_audio_are_verified(self):
        recipes = ET.Element("assets")
        asset = ET.SubElement(recipes, "file", path="modloader/shared/Sound/audio/sfx.RAW")
        ET.SubElement(asset, "literal", start="0", size="5")
        self.files["engine/recipes.gz"] = xml(recipes)
        self.pack()
        self.probe(failure="Missing engine import data")
        for parent, kind, key in ((recipes, "library", "engine/import.bin"),
                                  (asset, "sample", "modloader/Sound/0001.wav")):
            ET.SubElement(parent, kind, path=key, sha=digest(b"bytes"))
            self.files["engine/recipes.gz"] = xml(recipes)
            self.files[key] = b"wrong"
            self.pack()
            self.probe(failure="different releases")
            self.files[key] = b"bytes"
        self.pack()
        self.probe()

    def test_layout_requires_registered_providers_and_declared_groups(self):
        key = "engine/layout.gz"
        for case, message in (
            ("absent", "different releases"), ("empty", "Unregistered or empty"),
            ("unregistered", "Unregistered or empty"), ("no native", "missing bundled native"),
            ("duplicate", "duplicate native"), ("wrong extension", "Invalid or duplicate native"),
            ("missing group", "Missing mod implementation"), ("bad registration", "Invalid embedded"),
        ):
            with self.subTest(case=case):
                self.files = fixture()
                layout = ET.fromstring(gzip.decompress(self.files[key]))
                native = layout.find("native")
                path = native.get("path")
                if case == "absent":
                    del self.files[path]
                elif case == "empty":
                    self.files[path] = b""
                    native.set("sha", digest(b""))
                elif case == "unregistered":
                    layout.remove(native)
                elif case == "no native":
                    for row in layout.findall("native"):
                        layout.remove(row)
                        del self.files[row.get("path")]
                elif case == "duplicate":
                    layout.findall("native")[1].set("id", native.get("id"))
                elif case == "wrong extension":
                    native.set("path", "modloader/Lighting/Settings.ini")
                    self.files[native.get("path")] = self.files.pop(path)
                elif case == "missing group":
                    ET.SubElement(layout, "mod", name="Missing")
                else:
                    layout.find("metadata").set("sha", "0" * 64)
                self.files[key] = xml(layout)
                self.pack()
                self.probe(failure=message)

    def test_mounted_providers_and_native_game_tables(self):
        key = "engine/layout.gz"
        layout = ET.fromstring(gzip.decompress(self.files[key]))
        for folder, leaf, target in (
            ("Legacy", "Legacy.asi", "native/Legacy.val"),
            ("Vehicle Handling", "data/handling.cfg", "files/data/handling.cfg"),
            ("Night Spray", "data/particle.cfg", "files/data/particle.cfg"),
        ):
            source = f"modloader/{folder}/{leaf}"
            self.files[source] = leaf.encode()
            ET.SubElement(layout, "mod", name=folder)
            ET.SubElement(layout, "file", src=source, path=f"modloader/shared/{folder}/{target}",
                          sha=digest(self.files[source]))
        self.files[key] = xml(layout)
        self.pack()
        self.probe()
        for name, content in self.files.items():
            path = self.old / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)
        self.assertIn("True", self.probe("compare"))
        self.files["modloader/Empty/options.ini"] = b"enabled=1"
        path = self.old / "modloader/Empty/options.ini"
        path.parent.mkdir()
        path.write_bytes(self.files["modloader/Empty/options.ini"])
        self.pack()
        self.probe("compare", "Missing mod implementation")

    def test_unsafe_payload_and_held_release(self):
        for name in (".player/pending.exe", "userfiles/story/dam-dialogue.dat"):
            with self.subTest(name=name):
                self.files = fixture()
                self.files[name] = b"untrusted"
                self.pack()
                self.probe(failure="Unrecognized package folder")
        for name in ("../escape", "/absolute", "modloader/folder/CON.txt", "modloader/file:stream", "modloader/link.",
                     r"modloader\..\escape"):
            with self.subTest(name=name):
                self.files = fixture()
                self.files[name] = b"bad"
                self.pack()
                self.probe(failure="unsafe relative path")
        self.files = fixture()
        self.files["RE3.exe"] = b"duplicate"
        self.pack()
        self.probe(failure="Duplicate manifest")
        manifest = self.package.with_suffix(".manifest.json")
        entries = json.loads(manifest.read_text())
        entries["credits.txt"] = entries.pop("RE3.exe")
        manifest.write_text(json.dumps(entries))
        self.probe(failure="duplicate entry")
        self.files = fixture()
        self.pack()
        manifest = self.package.with_suffix(".manifest.json")
        manifest.write_text(manifest.read_text().replace(digest(b"synthetic new engine"),
            "7c11b4f279aeba6b7aa6d2ade5625a04d90ac3bb6322f37087cf8008892d65ca"))
        self.probe(failure="security hold")
        self.assertFalse((self.root / "escape").exists())

    def test_refuse_overwrite_and_interruption(self):
        self.installed_release()
        before = self.snapshot()
        self.probe("abort", "Injected interruption")
        self.assertFalse(self.new.exists())
        self.probe("swap", "checksum")
        self.assertEqual(self.snapshot(), before)
        self.pack()
        self.probe("newsave", "list of saved games")
        self.probe("changed", "settings or saves changed")
        before["userfiles/story/GTA3sf2.b"] = b"save"
        before["re3.ini"] += b"modified"
        self.assertEqual(self.snapshot(), before)
