import csv
from hashlib import sha256
import json
import os
import struct
import subprocess
from tempfile import TemporaryDirectory
from pathlib import Path
import unittest
from xml.etree import ElementTree

from tools.open_beta.package import candidate_preset
from tools.open_beta.shortcuts import BASE, ICON, LINKS, SETUP, create_links
from tools.open_beta.verify import ROOT, HERE, HOST, ICON_SOURCE, verify_link


class PackageTests(unittest.TestCase):
    def test_registered_mods_and_credits(self):
        manifest = json.loads((HERE / "manifest.json").read_bytes())
        root = ROOT / "mods/open_beta"
        for path in [*root.glob("modloader/**/*.xml"), ROOT / "docs/credits.txt"]:
            key = path.relative_to(root).as_posix() if path.name != "credits.txt" else path.name
            self.assertEqual(sha256(path.read_bytes()).hexdigest(), manifest[key], key)
            if path.suffix == ".xml":
                ElementTree.parse(path)
        keys = {key for key in manifest if key.startswith("modloader/") and key.endswith(("/mod.xml", "/collection-pack.xml"))}
        self.assertEqual(keys, {p.relative_to(root).as_posix() for p in root.glob("modloader/**/*.xml")})

    def feature_table(self):
        guide = (ROOT / "docs/FEATURES.md").read_text(encoding="utf-8")
        tables = [block for block in guide.split("\n\n") if block.startswith("|")]
        self.assertEqual(len(tables), 1)
        header, separator, *rows = tables[0].splitlines()
        self.assertEqual(header, "| Category | Feature | What changes |")
        self.assertEqual(separator, "| --- | --- | --- |")
        for row in rows:
            self.assertEqual(row.count("|"), 4, row)
            self.assertRegex(row, r"^\| [^|]+ \| \*\*[^|]+\*\*.* \| .+ \|$")
        return "\n".join(rows)

    def test_readme_coverage(self):
        with (HERE / "switches.csv").open(newline="", encoding="utf-8-sig") as file:
            rows = list(csv.DictReader(file))
        guide = (ROOT / "README.md").read_text(encoding="utf-8")
        for path in ("docs/FEATURES.md", "mods/open_beta/Read%20Me.txt", "docs/BUILDING.md"):
            self.assertIn(f"({path})", guide)
        catalogue = (ROOT / "docs/COMPONENTS.md").read_text(encoding="utf-8")
        table = self.feature_table()
        self.assertNotIn("demo", table.lower())
        rows = [row for row in rows if row["Story"]]
        self.assertEqual(len(rows), 35)
        for row in rows:
            self.assertIn("**" + row["Menu"].split(" / ")[-1] + "**", table)
            self.assertIn("**" + row["Menu"] + "**", catalogue)
        listed = 0
        for group, parts in json.loads((HERE / "components.json").read_bytes()).items():
            for component in parts:
                name = component.split("/")[-1]
                self.assertIn(name, catalogue)
                if group == "E3 Demo Mission" or "/E3 Presentation/" in component:
                    continue
                self.assertIn(name, table)
                listed += 1
        self.assertEqual(listed, 128)

    def test_player_guides_cover_shared_slots_and_presets(self):
        for path in ("docs/FEATURES.md", "mods/open_beta/Read Me.txt"):
            guide = (ROOT / path).read_text(encoding="utf-8")
            for term in ("[Mods]", "[Preset.City Lights]", 're3.exe --preset "City Lights"',
                         "race-n-chase.ini", "empty slot",
                         "https://github.com/thelink2012/modloader/blob/master/doc/readme/Readme.md#installing-modifications"):
                self.assertIn(term, guide, path)
            self.assertNotIn("Beta Demo", guide, path)
        details = (ROOT / "docs/BUILDING.md").read_text(encoding="utf-8")
        for term in (r"userfiles\classic", r"userfiles\story", r"userfiles\demo",
                     "GTA3sf1.b", ".darkel", "My Sunset=70"):
            self.assertIn(term, details)

    def test_player_acknowledgements(self):
        for path in ("README.md", "mods/open_beta/Read Me.txt"):
            lines = (ROOT / path).read_text(encoding="utf-8").splitlines()
            thanks = [line for line in lines if line.startswith("Special thanks")]
            self.assertEqual(len(thanks), 1, path)
            self.assertIn("Norbi", thanks[0])
            self.assertIn("rebeldavid2010", thanks[0])
            self.assertNotIn("Alex Moreau", thanks[0])

    def test_additional_features(self):
        guide = self.feature_table()
        for name in ("Police Door Cover", "Blood Splatter", "Detached Heads", "Explosion Lighting",
                     "Weapon Recoil", "Alpha Colt and Uzi", "Player Walk", "E3 Space Paint",
                     "Manana Horn", "Yakuza Stinger Trim", "Liberty City Plates", "Headlight Lens Flares",
                     "Big Ass Bagels", "Gold Bullion", "Donkey Does Dallas", "Canopy Shadows",
                     "Cartel Summer D", "Petrol Advertising", "Esperanto hydraulics"):
            self.assertIn(f"**{name}**", guide)
        for text in ("Blista", "coffee stand", "I Scream, You Scream", "Bad Business"):
            self.assertIn(text, guide)

    def test_windows_icon(self):
        data = (ROOT / "src/platform/race-n-chase.ico").read_bytes()
        sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
        self.assertEqual(struct.unpack_from("<HHH", data), (0, 1, len(sizes)))
        for i, size in enumerate(sizes):
            w, h, _, _, planes, bits, length, offset = struct.unpack_from("<BBBBHHII", data, 6 + 16*i)
            self.assertEqual((w or 256, h or 256, planes, bits), (size, size, 1, 32))
            self.assertLessEqual(offset + length, len(data))
            self.assertEqual(data[offset:offset+8], bytes.fromhex("89504e470d0a1a0a"))
            self.assertEqual(struct.unpack_from(">II", data, offset + 16), (size, size))

    def test_candidate_preset(self):
        key = b"loose-vehicle-feb628078d9fbd6a89db\r\n"
        start = b"[Profiles.Beta.IncludeMods]\r\nother\r\n"
        rest = (b"[Profiles.Beta.Priority]\r\n[Profiles.Beta.KnownFolders]\r\n"
                + key + b"[Profiles.Demo.Config]\r\n[Profiles.Story.Config]\r\n")
        self.assertEqual(candidate_preset(start + key + rest), start + rest)
        with self.assertRaises(ValueError):
            candidate_preset(start + rest)

    def test_shared_preset(self):
        preset = (ROOT / "mods/open_beta/profiles/Beta.ini").read_text()
        self.assertNotIn("[Profiles.Demo.", preset)
        self.assertNotIn("iii-beta-demo", preset)
        self.assertEqual(preset.count("extended-manual-reload"), 1)
        self.assertIn("extended-manual-reload", preset.split("[Profiles.Beta.Priority]")[0])
        self.assertIn("beta-darkel", preset)
        colours = "loose-vehicle-feb628078d9fbd6a89db"
        self.assertNotIn("beta-menu-colours", preset)
        self.assertEqual(preset.splitlines().count(colours), 1)
        self.assertIn(colours, preset.split("[Profiles.Beta.KnownFolders]")[1].split("[")[0].splitlines())

    @unittest.skipUnless(os.name == "nt", "Windows shell links")
    def test_shortcuts(self):
        links = create_links(Path.cwd().anchor)
        self.assertEqual(len(links), 3)
        self.assertEqual([name for name, args in LINKS.items() if "--stock" in args], [BASE])
        for name, data in links.items():
            verify_link(name, data)
            with self.assertRaises(ValueError):
                verify_link(name, data[:-6] + b"X" + data[-5:])
        with self.assertRaises(ValueError):
            verify_link(BASE, links["Open Beta - Story.lnk"])

    @unittest.skipUnless(os.name == "nt", "Windows shell links")
    def test_shortcut_setup_after_move(self):
        with TemporaryDirectory() as temp:
            folder = Path(temp) / "Race'n'Chase test"
            (folder / HOST).parent.mkdir(parents=True)
            (folder / HOST).touch()
            (folder / ICON).write_bytes(ICON_SOURCE.read_bytes())
            (folder / SETUP).write_bytes((HERE / SETUP).read_bytes())
            for name, data in create_links(folder.anchor).items():
                (folder / name).write_bytes(data)
            for path in (folder, Path(temp) / "Moved & extracted"):
                if folder != path:
                    folder.rename(path)
                subprocess.run([os.environ["ComSpec"], "/d", "/c", SETUP], cwd=path,
                               check=True, stdin=subprocess.DEVNULL, timeout=30)
                results = subprocess.check_output([
                    "powershell.exe", "-NoProfile", "-NonInteractive", "-Command", """
                    $shell = New-Object -ComObject WScript.Shell
                    $items = foreach ($file in Get-ChildItem -Filter *.lnk) {
                        $link = $shell.CreateShortcut($file.FullName)
                        @{$file.Name = @($link.TargetPath, $link.Arguments, $link.IconLocation)}
                    }
                    ConvertTo-Json -InputObject $items -Compress
                    """], cwd=path)
                found = {k: v for row in json.loads(results) for k, v in row.items()}
                self.assertEqual(found, {name: [str(path / HOST), args, str(path / ICON) + ",0"]
                                         for name, args in LINKS.items()})
