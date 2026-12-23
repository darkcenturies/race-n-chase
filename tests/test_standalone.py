from pathlib import Path
import tempfile
import unittest

from standalone.build import DATA, GROUPS, OMIT, check_mod_files, destination, layout
from standalone.recipes import Recipes, spans


class StandaloneTests(unittest.TestCase):
    def test_feature_folders(self):
        routes = layout()
        folders = {target.split("/")[1] for target in routes.values()}
        self.assertEqual(len(folders), len(GROUPS))
        self.assertEqual(len(folders), 46)
        self.assertTrue(folders.isdisjoint({"GTA 2000", "GTA III Beta", "GTA III Beta Story", "shared"}))
        for source, expected in {
            "modloader/shared/Trainer/trainer-re3.dll": "modloader/Trainer/trainer-re3.dll",
            "modloader/GTA 2000/Catalina TV Outfit/mod.xml": "modloader/Beta Cast/Catalina TV Outfit/mod.xml",
            "profiles/GTA III Beta Story/claude/a.dff": "modloader/Beta Claude/Outfits/a.dff",
            "modloader/Oicho-Kabu Casino/casino.dff": "modloader/City & Roads/Oicho-Kabu Casino/casino.dff",
            "modloader/shared/Classic Wheels/Dark Wheels/variants/GTA III Beta/texture-overlays/models/misc.txd":
                "modloader/Beta Vehicles/Dark Wheels/variants/Beta/texture-overlays/models/misc.txd",
            "runtime/re3/models/menu.txd": DATA + "resources/models/menu.txd",
            "runtime/re3/modloader/.data/plugins/gta3/std.fx.dll": DATA + "plugins/gta3/std.fx.dll",
        }.items():
            self.assertEqual(destination(source, routes), expected)
        with self.assertRaises(ValueError):
            destination("modloader/shared/Unknown/mod.xml", routes)
        self.assertFalse({"vcruntime140.dll", "msvcp140.dll", "vcruntime140_1.dll",
                          "msvcp140_codecvt_ids.dll"} & OMIT)

    def test_native_folders_survive_zip_extraction(self):
        names = {"modloader/" + group.split(" / ")[-1] + "/Read Me.txt" for group in GROUPS}
        names.add(DATA + "Flac.dll")
        check_mod_files(names)
        names.remove("modloader/Beta HUD/Read Me.txt")
        with self.assertRaises(ValueError):
            check_mod_files(names)

    def test_only_differences_in_script_patch(self):
        source = bytes(range(200))
        edited = b"intro" + source[:96] + b"edited" + source[96:]
        self.assertEqual(list(spans(source, edited)), [(5, 0, 96), (107, 96, 104)])
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "models").mkdir()
            (root / "data").mkdir()
            (root / "models/gta3.img").touch()
            (root / "models/gta3.dir").touch()
            (root / "data/main.scm").write_bytes(source)
            recipes = Recipes(root, None)
            self.assertTrue(recipes.encode("mod/files/data/main.scm", "mission", edited))
            self.assertEqual(recipes.literal, b"introedited")
            self.assertEqual(len(recipes.xml.findall("file/copy")), 2)
            self.assertEqual((root / "data/main.scm").read_bytes(), source)
