import csv
from hashlib import sha256
import json
import struct
from pathlib import Path
import unittest
from xml.etree import ElementTree

from mods.open_beta.additions import EXTRA
from tools.open_beta.verify import ROOT, HERE


class PackageTests(unittest.TestCase):
    def test_registered_mods_and_credits(self):
        manifest = json.loads((HERE / "manifest.json").read_bytes())
        root = ROOT / "mods/open_beta/modloader"
        expected = set()
        for key, digest in manifest.items():
            if key.startswith("modloader/") and key.endswith(("/mod.xml", "/collection-pack.xml")):
                path = root / Path(key).parent.name / Path(key).name
                self.assertNotIn(path, expected)
                expected.add(path)
                self.assertEqual(sha256(path.read_bytes()).hexdigest(), digest, key)
                ElementTree.parse(path)
        for label, item in EXTRA.items():
            if not item["id"].startswith("loose-vehicle-"):
                path = root / label / "mod.xml"
                self.assertNotIn(path, expected)
                expected.add(path)
                registration = ElementTree.parse(path).getroot()
                self.assertEqual((registration.get("name"), registration.get("id")), (label, item["id"]))
        self.assertEqual(expected, set(root.rglob("*.xml")))
        credits = (ROOT / "docs/credits.txt").read_bytes()
        team = credits.split(b"  1xSYS/HAYA", 1)[0]
        for name in (b"Alex Moreau (AlexMoreau888)", b"FulGer (FulGerNet)"):
            self.assertIn(b"  " + name.ljust(35) + b"| Team member.", team)
        self.assertEqual(sha256(credits).hexdigest(),
                         "20972d2a46df3038e5ef15eacf6feb2a7575fa8693bf133ac6c6458ae94d6d3a")

    def feature_table(self):
        guide = (ROOT / "README.md").read_text(encoding="utf-8")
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
        for path in ("mods/open_beta/modloader", "mods/open_beta/Read%20Me.txt", "THIRD-PARTY-NOTICES.md"):
            self.assertIn(f"({path})", guide)
        catalogue = json.loads((HERE / "components.json").read_bytes())
        table = self.feature_table()
        self.assertNotIn("demo", table.lower())
        rows = [row for row in rows if row["Story"]]
        self.assertEqual(len(rows), 35)
        for row in rows:
            self.assertIn("**" + row["Menu"].split(" / ")[-1] + "**", table)
            self.assertIn(row["Menu"], catalogue)
        listed = 0
        for group, parts in catalogue.items():
            for component in parts:
                name = component.split("/")[-1]
                if group == "E3 Demo Mission" or "/E3 Presentation/" in component:
                    continue
                self.assertIn(name, table)
                listed += 1
        self.assertEqual(listed, 128)

    def test_player_guides_cover_shared_slots_and_presets(self):
        for path in ("README.md", "mods/open_beta/Read Me.txt"):
            guide = (ROOT / path).read_text(encoding="utf-8")
            for term in ("[Mods]", "[Preset.City Lights]", 'rnc.exe --preset "City Lights"',
                         "race-n-chase.ini", "empty slot",
                         "https://github.com/thelink2012/modloader/blob/master/doc/readme/Readme.md#installing-modifications"):
                self.assertIn(term, guide, path)
            self.assertNotIn("Beta Demo", guide, path)
        details = (ROOT / "README.md").read_text(encoding="utf-8")
        for term in (r"userfiles\classic", r"userfiles\story", r"userfiles\demo",
                     "GTA3sf1.b", ".darkel", "My Sunset=70"):
            self.assertIn(term, details)

    def test_player_acknowledgements(self):
        for path in ("README.md", "mods/open_beta/Read Me.txt", "THIRD-PARTY-NOTICES.md"):
            guide = (ROOT / path).read_text(encoding="utf-8").replace("**", "")
            heading = "### SP-RP Team" if path == "README.md" else "Open Beta team"
            team = guide.split(heading + "\n", 1)[1].strip().split("\n\n", 1)[0]
            for name in ("Norbi", "Alex Moreau (AlexMoreau888)", "rebeldavid2010", "FulGer (FulGerNet)"):
                self.assertEqual(team.count(name), 1, path)
            if path != "THIRD-PARTY-NOTICES.md":
                thanks = [line for line in guide.splitlines() if line.startswith("Special thanks")]
                self.assertEqual(len(thanks), 1, path)
                self.assertIn("GTA3D", thanks[0])
                self.assertIn("re3", thanks[0])

    def test_story_credits_include_the_team_once(self):
        overlay = (ROOT / "src/renderer/upstream.patch").read_text(encoding="utf-8")
        team = overlay.split("+namespace BetaCredits {", 1)[1].split("+} // namespace BetaCredits", 1)[0]
        rows = (ROOT / "mods/open_beta/team.txt").read_text(encoding="ascii").splitlines()
        self.assertEqual(rows, ["GTA III BETA", "TECVALKYRIE", "NORBI", "ALEX MOREAU",
                                "REBELDAVID2010", "FULGER"])
        for name in rows:
            self.assertNotIn(name, team)
        self.assertIn("TeamCredits::Rows()", team)
        self.assertIn("(int(rows.size()) - 2) * 42", team)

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
        for name in ("race-n-chase.ico", "rnc.ico"):
            self.check_windows_icon((ROOT / "src/platform" / name).read_bytes())

    def check_windows_icon(self, data):
        sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
        self.assertEqual(struct.unpack_from("<HHH", data), (0, 1, len(sizes)))
        for i, size in enumerate(sizes):
            w, h, _, _, planes, bits, length, offset = struct.unpack_from("<BBBBHHII", data, 6 + 16*i)
            self.assertEqual((w or 256, h or 256, planes, bits), (size, size, 1, 32))
            self.assertLessEqual(offset + length, len(data))
            self.assertEqual(data[offset:offset+8], bytes.fromhex("89504e470d0a1a0a"))
            self.assertEqual(struct.unpack_from(">II", data, offset + 16), (size, size))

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
