import csv
from hashlib import sha256
import json
import os
from pathlib import Path
import unittest
from xml.etree import ElementTree

from shortcuts import BASE, LINKS, create_links
from verify import HERE, verify_link


class PackageTests(unittest.TestCase):
    def test_registered_mods_and_credits(self):
        manifest = json.loads((HERE / "manifest.json").read_bytes())
        root = HERE.parent
        for path in [*root.glob("modloader/**/*.xml"), root / "docs/credits.txt"]:
            key = path.relative_to(root).as_posix() if path.name != "credits.txt" else path.name
            self.assertEqual(sha256(path.read_bytes()).hexdigest(), manifest[key], key)
            if path.suffix == ".xml":
                ElementTree.parse(path)
        keys = {key for key in manifest if key.startswith("modloader/") and key.endswith(("/mod.xml", "/collection-pack.xml"))}
        self.assertEqual(keys, {p.relative_to(root).as_posix() for p in root.glob("modloader/**/*.xml")})

    def test_readme_coverage(self):
        with (HERE / "switches.csv").open(newline="", encoding="utf-8-sig") as file:
            rows = list(csv.DictReader(file))
        guide = (HERE.parent / "README.md").read_text(encoding="utf-8")
        catalogue = (HERE.parent / "docs/COMPONENTS.md").read_text(encoding="utf-8")
        self.assertNotIn("demo", guide.lower())
        rows = [row for row in rows if row["Story"]]
        self.assertEqual(len(rows), 35)
        for row in rows:
            self.assertIn(row["Menu"].split(" / ")[-1], guide)
            self.assertIn("**" + row["Menu"] + "**", catalogue)
        listed = 0
        for group, parts in json.loads((HERE / "components.json").read_bytes()).items():
            for component in parts:
                name = component.split("/")[-1]
                self.assertIn(name, catalogue)
                if group == "E3 Demo Mission" or "/E3 Presentation/" in component:
                    continue
                self.assertIn(name, guide)
                listed += 1
        self.assertEqual(listed, 128)

    def test_shared_preset(self):
        preset = (HERE.parent / "profiles/Beta.ini").read_text()
        self.assertNotIn("[Profiles.Demo.", preset)
        self.assertNotIn("iii-beta-demo", preset)
        self.assertEqual(preset.count("extended-manual-reload"), 1)
        self.assertIn("extended-manual-reload", preset.split("[Profiles.Beta.Priority]")[0])
        self.assertIn("beta-darkel", preset)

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
