"""Check linked menu membership against the bundled switch and add-on lists."""
import csv
import json
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[1]
BETA = ROOT / "mods/open_beta"
MEMBER = re.compile(r'RNC_PACK_MEMBER\((\d+), "([^"]+)", "([a-z0-9-]+)", "([^"]+)"\)')


class OpenBetaPacks(unittest.TestCase):
    def setUp(self):
        self.rows = []
        for line in (BETA / "OpenBetaPacks.inc").read_text(encoding="ascii").splitlines():
            if not line or line.startswith("//"):
                continue
            row = MEMBER.fullmatch(line)
            self.assertIsNotNone(row, line)
            index, name, key, label = row.groups()
            self.rows.append((int(index), name, key, label))

    def test_complete_linked_menu(self):
        with (BETA / "baseline/switches.csv").open(encoding="utf-8-sig", newline="") as stream:
            ids = {row["Id"] for row in csv.DictReader(stream)}
        # Linked profiles expose the corner logo and select the Demo mission at launch.
        ids.remove("iii-beta-demo")
        ids.add("e3-logo")
        additions = json.loads((BETA / "additions.json").read_bytes())["mods"]
        ids.update(mod["id"] for mod in additions.values())
        ids.remove("fusionfix-re3")
        ids.remove("valkyrie-trainer-settings")
        self.assertCountEqual([row[2] for row in self.rows], ids)
        # Both loose folders have generated vehicle IDs despite their actual content.
        groups = {key: name for _, name, key, _ in self.rows}
        self.assertEqual(groups[additions["Cartel Summer D"]["id"]], "Characters")
        self.assertEqual(groups[additions["Petrol Advertising"]["id"]], "City & Roads")

    def test_navigation(self):
        sizes = [("City & Roads", 6), ("Characters", 6), ("Vehicles", 8),
                 ("Combat", 6), ("Missions", 5), ("World & Effects", 9),
                 ("HUD & Menus", 9), ("Audio", 3)]
        self.assertEqual([(i, name) for i, name, _, _ in self.rows],
                         [(i, name) for i, (name, count) in enumerate(sizes) for _ in range(count)])
        self.assertEqual(len({(i, label.casefold()) for i, _, _, label in self.rows}), len(self.rows))

    def test_beta_prefix_only_for_exclusive_mods(self):
        # A legacy beta- or e3- ID does not imply exclusive use.
        shared = {
            "beta-door-cover", "beta-shot-kick", "beta-player-walk",
            "beta-blast-light", "beta-headlight-flares", "beta-manana-horn",
            "e3-ambient-occlusion", "e3-light-glows", "e3-lit-tiles",
            "e3-handling", "extended-manual-reload", "valkyrie-buskers",
        }
        self.assertEqual({key for _, _, key, label in self.rows
                          if not label.startswith("Beta ")}, shared)
        for _, _, key, label in self.rows:
            self.assertNotIn("(Beta)", label, key)
            self.assertNotIn("Beta Beta ", label, key)

    def test_engine_source_registration(self):
        sources = (ROOT / "src/engine/sources.txt").read_text().splitlines()
        self.assertIn("repo|engine/src/core/OpenBetaPacks.inc|mods/open_beta/OpenBetaPacks.inc", sources)
