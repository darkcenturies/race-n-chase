"""Verify the fire escape selection without requiring game files."""
import json
import unittest
from unittest.mock import patch
from xml.etree import ElementTree as ET

from mods.open_beta import build, garage
from mods.open_beta.recipes import digest


class FireEscapeTests(unittest.TestCase):
    def test_only_the_four_reviewed_replacements_are_omitted(self):
        baseline = json.loads((build.SOURCE / "baseline/manifest.json").read_bytes())
        expected = {"firescapa1.dff", "firescapb1.dff", "block3_fireesc_1.dff", "block3_fireesc_2.dff"}
        self.assertEqual(garage.ORIGINALS.keys(), expected)
        self.assertEqual(garage.INPUTS, {garage.CITY + f: baseline[garage.CITY + f] for f in expected})
        routes = build.layout()
        for path in garage.INPUTS:
            self.assertEqual(build.destination(path, routes),
                             "modloader/City & Roads/Portland/City/" + path.split("/")[-1])
            with self.assertRaisesRegex(ValueError, "Unexpected fire escape"):
                garage.omit(path, b"new mesh")
            with patch.dict(garage.INPUTS, {path: digest(b"opaque mesh")}):
                self.assertTrue(garage.omit(path, b"opaque mesh"))
        for path in ("other/firescapa1.dff", garage.CITY + "iten_details7.dff", garage.CITY + "fire_platform.dff"):
            self.assertFalse(garage.omit(path, b"keep"))

    def test_variants_shadow_cached_files_without_shipping_models(self):
        recipes = ET.Element("assets")
        src = ET.SubElement(recipes, "source", path=garage.IMAGE, sha="wrong")
        with self.assertRaisesRegex(ValueError, "Classic PC source"):
            garage.add_classic_recipes(recipes)
        src.set("sha", garage.SOURCES[garage.IMAGE])
        garage.add_classic_recipes(recipes)
        files = recipes.findall("file")
        self.assertEqual(len(files), 4)
        for node in files:
            name = node.get("path").split("/variants/GTA III Beta/")[1]
            start, size, expected = garage.ORIGINALS[name]
            self.assertEqual(node.attrib, dict(path=garage.VARIANT + name, size=str(size), sha=expected))
            self.assertEqual([part.tag for part in node], ["copy"])
            self.assertEqual(node[0].attrib, dict(source=garage.IMAGE, start=str(start), size=str(size)))
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            garage.add_classic_recipes(recipes)
        self.assertEqual(recipes.findall("file"), files)

    def test_build_verifies_each_clump_before_writing_recipes(self):
        recipes = ET.Element("assets")
        originals = {"a.dff": (0, 3, digest(b"one")), "b.dff": (5, 3, digest(b"two"))}
        with patch.object(garage, "ORIGINALS", originals):
            with self.assertRaisesRegex(ValueError, "b.dff"):
                garage.add_classic_recipes(recipes, {garage.IMAGE: b"one..bad"}.__getitem__)
            self.assertEqual(len(recipes), 0)
            garage.add_classic_recipes(recipes, {garage.IMAGE: b"one..two"}.__getitem__)
        self.assertEqual([n.get("path") for n in recipes], [garage.VARIANT + n for n in originals])
