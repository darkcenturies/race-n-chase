"""Verify the exact ZIP ranges and installed bytes for a partial update."""
import gzip
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET
import zipfile

from tools.open_beta.build import scan_defender
if __package__:
    from .test_update_engine import CSC, ROOT, digest, fixture, rename_player, xml
else:
    from test_update_engine import CSC, ROOT, digest, fixture, rename_player, xml

INVENTORY = "engine/manifest.json"
LAYOUT = "engine/layout.gz"
MODEL = "modloader/City/Building.dff"
CLI = r'''
using System;
using System.IO;
using RaceNChase.Updater;
class Probe {
    static int Main(string[] args) {
        try {
            string root = Path.GetFullPath("installed"), output = Path.GetFullPath("download");
            var release = new Release { BaseHash = args[0], ManifestHash = args[1],
                Files = new[] {new GitHubReleases.Asset { id = 1, name = "update.zip", size = new FileInfo("target.zip").Length }} };
            bool payload = false;
            var changes = new ChangedFiles(release, root, (offset, size, dest) => {
                if (payload && args[2] == "unsupported") throw new RangeUnavailableException();
                Console.WriteLine(offset + " " + size);
                using (var f = File.OpenRead("target.zip")) {
                    f.Position = offset;
                    var buffer = new byte[size];
                    if (f.Read(buffer, 0, (int)size) != size) throw new Exception();
                    dest.Write(buffer, 0, buffer.Length);
                }
            });
            Console.WriteLine("plan " + changes.Count + " " + changes.Bytes);
            payload = true;
            changes.Prepare(root, output, (label, percent) => {
                if (args[2] == "cancel") throw new OperationCanceledException();
            });
            var plan = changes.Inspect(root, output, delegate {});
            if (args[2] == "modify") File.WriteAllText(Path.Combine(root,"OpenAL32.dll"), "edited");
            UpdateEngine.InstallInPlace(plan, null, release.BaseHash);
            return 0;
        } catch(Exception e) { Console.Error.WriteLine(e); return 2; }
    }
}
'''


def inventory(files):
    return json.dumps({k: digest(v) for k, v in files.items()}).encode()


@unittest.skipUnless(os.name == "nt" and CSC.is_file(), "Requires Windows .NET Framework")
class ChangedFilesTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.folder = Path(temp.name)
        cls.app = cls.folder / "probe.exe"
        (cls.folder / "Probe.cs").write_text(CLI, encoding="utf-8")
        src = ROOT / "updater"
        subprocess.run([CSC, "/nologo", "/target:exe", "/platform:x64", "/warnaserror+",
                        "/r:System.IO.Compression.dll", "/r:System.IO.Compression.FileSystem.dll",
                        "/r:System.Web.Extensions.dll", "/r:System.Xml.Linq.dll",
                        "/out:probe.exe", src / "UpdateEngine.cs", src / "GitHubReleases.cs",
                        src / "ReleaseIndex.cs", src / "ReleaseRanges.cs", src / "ChangedFiles.cs",
                        "Probe.cs"], check=True, cwd=cls.folder, creationflags=subprocess.CREATE_NO_WINDOW)
        scan_defender(cls.folder)

    def setUp(self):
        temp = tempfile.TemporaryDirectory(dir=self.folder)
        self.addCleanup(temp.cleanup)
        self.work = Path(temp.name)
        (self.work / "download").mkdir()
        self.root = self.work / "installed"
        self.old = fixture()
        self.personal = {"race-n-chase.ini": b"[Game]\nDataPath=X:\\GTA\n",
                         "userfiles/story/GTA3sf1.b": b"save", "modloader/Extra/custom.dff": b"local",
                         "Demo.lnk": b"player shortcut"}
        for k, data in {**self.old, INVENTORY: inventory(self.old), **self.personal}.items():
            f = self.root / k
            f.parent.mkdir(exist_ok=True, parents=True)
            f.write_bytes(data)
        self.new = self.old.copy()

    def change(self, engine=False, mod=False):
        layout = ET.fromstring(gzip.decompress(self.old[LAYOUT]))
        if engine:
            self.new["re3.exe"] = b"next player"
            self.new["re3.pdb"] = b"next symbols"
            layout.set("player", digest(self.new["re3.exe"]))
            layout.set("symbols", digest(self.new["re3.pdb"]))
        if mod:
            self.new[MODEL] = b"updated model"
            layout.find("file").set("sha", digest(self.new[MODEL]))
        self.new[LAYOUT] = xml(layout)

    def update(self, mode="install"):
        path = self.work / "target.zip"
        raw = inventory(self.new)
        target = {**self.new, INVENTORY: raw}
        if mode == "corrupt":
            target[MODEL] = b"wrong model"
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
            for k, v in target.items():
                z.writestr(k, v)
        with zipfile.ZipFile(path) as z:
            def span(name):
                info = z.getinfo(name)
                return (info.header_offset, 30 + len(name.encode()) + info.compress_size)
            end = path.stat().st_size - 22
            metadata = [(end, 22), (z.start_dir, end-z.start_dir), span(INVENTORY)]
            payload = [span(k) for k in self.new if self.old.get(k) != self.new[k]]
        expected = digest(raw).upper() if mode == "uppercase" else digest(raw)
        p = subprocess.run([self.app, digest(inventory(self.old)),
                            "f"*64 if mode == "badbase" else expected, mode],
                           cwd=self.work, text=True, capture_output=True, creationflags=subprocess.CREATE_NO_WINDOW)
        if mode not in ("install", "uppercase"):
            self.assertEqual(p.returncode, 2, p.stdout + p.stderr)
            for k in ("re3.exe", MODEL, LAYOUT, INVENTORY):
                self.assertEqual((self.root/k).read_bytes(), inventory(self.old) if k == INVENTORY else self.old[k])
            return p.stderr
        self.assertEqual(p.returncode, 0, p.stderr)
        lines = [f"{a} {b}" for a, b in metadata]
        lines.append(f"plan {len(payload)} {sum(n for _, n in payload)}")
        lines.extend(f"{a} {b}" for a, b in payload)
        self.assertEqual(p.stdout.splitlines(), lines)
        for k, data in {**target, **self.personal}.items():
            self.assertEqual((self.root/k).read_bytes(), data, k)
        for k in self.old.keys() - self.new.keys():
            self.assertFalse((self.root/k).exists())

    def test_engine_and_companions_without_mod_downloads(self):
        self.change(engine=True)
        self.update()

    def test_map_menu_and_roll_update_without_player_or_original_assets(self):
        # Direct launcher inputs need no new layout or player. The existing
        # audio fixture represents the already installed credits provider.
        assets = {"modloader/City & Roads/locations.dat": "locations.dat",
                  "modloader/Beta Credits/team.txt": "team.txt",
                  "engine/profiles/open-beta-menu.tsv": "menu.tsv"}
        self.old["modloader/Beta Credits/voice.wav"] = b"existing audio fixture"
        for key in assets:
            self.old[key] = b"old data"
        for key in [*assets, "modloader/Beta Credits/voice.wav"]:
            dest = self.root / key
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(self.old[key])
        (self.root / INVENTORY).write_bytes(inventory(self.old))
        self.new = self.old.copy()
        for key, name in assets.items():
            self.new[key] = (ROOT / "mods/open_beta" / name).read_bytes()
        self.update()

    def test_selective_upgrade_renames_player_and_both_shortcuts(self):
        self.change(engine=True)
        rename_player(self.new)
        del self.personal["Demo.lnk"]
        (self.root / "Demo.lnk").write_bytes(self.old["Demo.lnk"])
        self.update()

    def test_migration_must_not_reuse_an_old_shortcut(self):
        rename_player(self.new)
        self.new["Demo.lnk"] = self.old["Demo.lnk"]
        self.assertIn("updated game shortcuts", self.update("stale-link"))

    def test_mod_only_after_migration_preserves_rnc_and_local_shortcut(self):
        rename_player(self.old)
        (self.root / "re3.exe").unlink()
        for key, data in {**self.old, INVENTORY: inventory(self.old), **self.personal}.items():
            path = self.root / key
            path.parent.mkdir(exist_ok=True, parents=True)
            path.write_bytes(data)
        self.new = self.old.copy()
        player = self.root / "rnc.exe"
        identity = player.stat().st_ino
        self.change(mod=True)
        self.update()
        self.assertEqual(player.stat().st_ino, identity)

    def test_mod_only_skips_player_and_other_mods(self):
        self.change(mod=True)
        self.update()

    def test_new_and_retired_files_and_combined_update(self):
        self.change(engine=True, mod=True)
        self.new["credits.txt"] = b"credits"
        self.update()

    def test_remove_only_needs_inventory(self):
        del self.new["cleo/tsconfig.json"]
        self.update()

    def test_uppercase_release_digest(self):
        self.change(engine=True)
        self.update("uppercase")

    def test_range_support_lost_after_check(self):
        self.change(mod=True)
        self.assertIn("RangeUnavailableException", self.update("unsupported"))

    def test_digest_mismatch_stops_before_writing(self):
        self.change(mod=True)
        self.assertIn("inventory digest", self.update("badbase"))

    def test_wrong_payload_stops_before_writing(self):
        self.change(mod=True)
        self.assertIn(MODEL, self.update("corrupt"))

    def test_changed_local_input_stops_install(self):
        self.change(mod=True)
        self.assertIn("OpenAL32.dll", self.update("modify"))

    def test_cancel_leaves_game_untouched(self):
        self.change(engine=True)
        self.assertIn("OperationCanceledException", self.update("cancel"))
