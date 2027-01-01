"""Verify the district model's replacement and manifest without shipping a game asset."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from xml.etree import ElementTree as ET
from zipfile import ZipFile

from mods.open_beta import build


class ClubPassage(unittest.TestCase):
    def test_require_the_reviewed_input_and_export(self):
        with TemporaryDirectory() as temp:
            root = Path(temp)
            export = root / "luigiclubout.dff"
            export.write_bytes(b"tiles")
            with ZipFile(root / "pair.zip", "w") as archive:
                archive.writestr(build.CLUB_MODEL, b"club")
                with self.assertRaisesRegex(ValueError, "Unexpected club"):
                    build.club_passage(root, archive)
                (root / "manifest.json").write_text(json.dumps({build.CLUB_MODEL: build.sha(b"club")}))
                with patch.object(build, "HERE", root):
                    with self.assertRaisesRegex(ValueError, "Unexpected tiled"):
                        build.club_passage(root, archive)
                    with patch.object(build, "CLUB_TILED", build.sha(b"tiles")):
                        self.assertEqual(build.club_passage(root, archive), b"tiles")

    def test_owned_by_district_with_no_second_install(self):
        src = build.destination(build.CLUB_MODEL, build.layout())
        self.assertEqual(src, "modloader/City & Roads/Hepburn Heights and Red Light District/luigiclubout.dff")
        recipes = ET.Element("assets")
        ET.SubElement(recipes, "file", path="other", install=src.upper())
        with patch.object(build, "check_map_files") as check:
            with self.assertRaisesRegex(ValueError, "Conflicting club"):
                build.check_models(Path(), ET.Element("layout"), recipes)
            self.assertEqual(check.call_args.args[2][build.CLUB_MODEL], build.CLUB_TILED)
