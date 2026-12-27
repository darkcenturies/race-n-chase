from pathlib import Path
import struct
import tempfile
import unittest
from xml.etree import ElementTree as ET

from mods.open_beta import chinatown as corner
from mods.open_beta.recipes import digest


def record(name):
    return struct.pack("<4sI22s42x", b"COLL", 64, name.encode("ascii"))


class ClassicCornerTests(unittest.TestCase):
    def test_trainer_checks_payload_and_unique_original_layout(self):
        layout = ET.Element("layout")
        hashes = {corner.TRAINER: "original"}
        row = ET.SubElement(layout, "file", src=corner.TRAINER, sha="original")
        with self.assertRaisesRegex(ValueError, "verified R2"):
            corner.check_trainer(layout, hashes, b"wrong")
        row.set("sha", "modified")
        with self.assertRaisesRegex(ValueError, "layout"):
            corner.check_trainer(layout, hashes, b"wrong")
        row.set("sha", "original")
        ET.SubElement(layout, "file", **row.attrib)
        with self.assertRaisesRegex(ValueError, "layout"):
            corner.check_trainer(layout, hashes, b"wrong")

    def test_only_chinatown_corner_overrides_are_retired(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            tree = ET.Element("layout")
            ET.SubElement(tree, "directory", path="modloader/GTA III Beta/Chinatown Brick Corner/files")
            corner_col = corner.CORNER + corner.COL
            other = record("Chinabuilds06")
            assets = {name: b"old model" for name in corner.MESHES}
            assets[corner_col] = record("Chinabuilds07")
            assets[corner.STREETS] = other + assets[corner_col] + record("LODnabuilds07")
            assets["neighbour.dff"] = b"keep"
            for name, data in assets.items():
                target = root / name
                target.parent.mkdir(exist_ok=True, parents=True)
                target.write_bytes(data)
                ET.SubElement(tree, "file", src=name, sha=digest(data))
            (root / corner_col).write_bytes(record("wrong"))
            with self.assertRaises(ValueError):
                corner.restore(root, tree)
            self.assertTrue(all((root / name).is_file() for name in assets))
            (root / corner_col).write_bytes(assets[corner_col])
            corner.restore(root, tree)
            self.assertEqual(len(tree.findall("directory")), 1)
            self.assertEqual({e.get("src"): e.get("sha") for e in tree.findall("file")},
                             {corner.STREETS: digest(other), "neighbour.dff": digest(b"keep")})
            self.assertEqual((root / corner.STREETS).read_bytes(), other)
            self.assertFalse(any((root / name).exists() for name in corner.MESHES | {corner_col}))

    def test_collision_rejects_truncation_and_duplicates(self):
        b = record("Chinabuilds07")
        for broken in (b[:-1], b + b, b + b"bad", b""):
            with self.assertRaises(ValueError):
                corner.strip_collision(broken, {"chinabuilds07"})

    def test_warm_cache_is_shadowed_by_local_game_data(self):
        recipes = ET.Element("assets")
        with self.assertRaises(ValueError):
            corner.add_classic_recipes(recipes)
        ET.SubElement(recipes, "source", path=corner.IMAGE, sha=corner.SOURCES[corner.IMAGE])
        corner.add_classic_recipes(recipes)
        files = recipes.findall("file")
        self.assertEqual(len(files), 6)
        self.assertEqual(len({n.get("path") for n in files}), 6)
        self.assertEqual(len(recipes.findall("source")), 2)
        for node in files:
            name = node.get("path").split("/variants/GTA III Beta/")[1]
            source, start, size, sha = corner.ORIGINALS[name]
            self.assertEqual(node.get("sha"), sha)
            self.assertEqual(node.find("copy").attrib, dict(source=source, start=str(start), size=str(size)))
            self.assertIsNone(node.get("install"))
        with self.assertRaises(ValueError):
            corner.add_classic_recipes(recipes)
