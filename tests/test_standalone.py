from pathlib import Path
import re
import tempfile
import unittest
from unittest.mock import patch
import json
from standalone import source, additions
from verify import HOST, digest

from standalone.build import LAUNCH, SOURCE, DATA, GROUPS, OMIT, check_mod_files, destination, layout
from standalone.recipes import Recipes, spans


class StandaloneTests(unittest.TestCase):
    def test_extra_lights_has_its_own_forever_switch(self):
        from standalone.forever import add_extra_lights
        from xml.etree import ElementTree as ET
        files = {}
        add_extra_lights(files.__setitem__)
        root = "GTA III Forever/Extra Lights/"
        mod = ET.fromstring(files[root + "mod.xml"])
        self.assertEqual(mod.get("id"), "extra-lights")
        self.assertEqual(mod.get("defaultEnabled"), "true")
        self.assertIsNone(mod.get("feature"))
        fixtures = files[root + "files/data/extra-lights.dat"].decode("ascii").splitlines()
        ids = set()
        for row in fixtures:
            model, name, radius = row.split()
            self.assertLess(len(name), 32)
            self.assertTrue(0 < float(radius) <= 24)
            self.assertNotIn(model, ids)
            ids.add(model)
        self.assertEqual(ids, {"836", "1243", "1258", "1404"})

    def test_facade_lookup_order_and_profile_scope(self):
        header = (SOURCE.parent / "src/source/FacadeWindowLayouts.h").read_text()
        entries = re.findall(r'^    \{"([^"]+)"(.*)', header, re.M)
        names = [name.casefold() for name, _ in entries]
        self.assertEqual(names, sorted(set(names)))
        self.assertGreater(len(names), 64)  # exercise the second shader page
        self.assertIn("true", dict(entries)["indmidbrwnten128"])
        self.assertNotIn("true", dict(entries)["bluewin256"])

    def test_forever_interface_is_optional_and_scoped(self):
        from standalone import forever
        from xml.etree import ElementTree as ET
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            for key in ("harbor-menu", "harbor-hud"):
                (folder / (key + ".val")).write_bytes(key.encode())
            manifest = ET.Element("layout")
            forever.add_interface(folder, manifest, folder)
            self.assertEqual(len(manifest), 4)
            for entry in manifest:
                self.assertTrue(entry.get("path").startswith("modloader/GTA III Forever/"))
                staged = folder / entry.get("src")
                self.assertEqual(digest(staged), entry.get("sha"))
                if staged.name == "mod.xml":
                    self.assertEqual(ET.parse(staged).getroot().get("defaultEnabled"), "false")

    def test_forever_module_override_still_requires_pin(self):
        from standalone import forever
        from xml.etree import ElementTree as ET
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            shared = folder / "modloader/shared/PixelGFX"
            shared.mkdir(parents=True)
            ini = shared / "PixelGFX.ini"
            ini.write_bytes(b"settings")
            module = folder / "candidate.val"
            module.write_bytes(b"reviewed")
            with patch.object(forever, "PIXEL", digest(module)), patch.object(
                    forever, "SETTINGS", digest(ini)), patch.object(forever, "stage"):
                manifest = ET.Element("layout")
                forever.add(folder, manifest, folder, module)
                self.assertEqual(digest(folder / manifest[0].get("src")), digest(module))
                module.write_bytes(b"changed")
                with self.assertRaises(ValueError):
                    forever.add(folder, manifest, folder, module)

    def test_profile_names_match_icon_setup(self):
        self.assertEqual(LAUNCH, {
            "Race'n'Chase.lnk": "--stock",
            "GTA III Beta Demo.lnk": "--demo",
            "GTA III Beta.lnk": "--story",
            "GTA III Forever.lnk": "--forever",
        })
        launcher = (SOURCE / "FirstLaunch.cs").read_text(encoding="utf-8")
        self.assertEqual(re.findall(r'"([^"]+\.lnk)"', launcher), list(LAUNCH))

    def test_source_bundle_requires_all_compiled_targets(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            binaries = source.binaries(path)
            self.assertEqual(len(binaries), 10)
            self.assertEqual(binaries[HOST], path / "engine/src/Release/re3.exe")
            archive = path / "assets"
            archive.write_bytes(b"fixture")
            (path / "source-lock.json").write_text(json.dumps({"archive": digest(archive), "host": "old"}))
            for name, file in binaries.items():
                file.parent.mkdir(parents=True, exist_ok=True)
                file.write_bytes(name.encode())
            commit = "1" * 40
            with patch.object(source, "HERE", path), patch.object(source, "revision", return_value=commit), \
                    patch.object(source, "verify_re3_release") as scan:
                source.record(path, commit)
                files, player = source.inputs(path, archive)
                self.assertEqual(files[HOST], binaries[HOST])
                scan.assert_called_with(binaries[HOST], player)
                binaries[HOST].write_bytes(b"changed")
                with self.assertRaisesRegex(ValueError, "outputs changed"):
                    source.inputs(path, archive)
                binaries[HOST].unlink()
                with self.assertRaises(FileNotFoundError):
                    source.inputs(path, archive)

    def test_complete_modpack(self):
        items = additions.EXTRA
        self.assertEqual(len(items), 18)
        self.assertEqual(len(additions.LOCK["assets"]), 148)
        self.assertEqual(len({m["id"] for m in items.values()}), len(items))
        routes = layout()
        for name in additions.LOCK["assets"]:
            self.assertIn(Path(name).suffix.lower(), {".dff", ".txd"})
            self.assertIn(destination(name, routes).split("/")[1], items)
        ini = additions.preset((source.ROOT / "profiles/Beta.ini").read_bytes()).decode()
        selected = ini.split("[Profiles.Beta.IncludeMods]")[1].split("[")[0].splitlines()
        for item in items.values():
            self.assertEqual(selected.count(item["id"]), 1)
        self.assertIn("extended-manual-reload", selected)
        with tempfile.TemporaryDirectory() as temp:
            with self.assertRaises(FileNotFoundError):
                additions.files(Path(temp))

    def test_feature_folders(self):
        routes = layout()
        folders = {target.split("/")[1] for target in routes.values()}
        self.assertEqual(len(folders), len(GROUPS))
        self.assertEqual(len(folders), 54)
        self.assertTrue(folders.isdisjoint({"GTA 2000", "GTA III Beta", "GTA III Beta Story", "shared"}))
        for source, expected in {
            "modloader/shared/Trainer/trainer-re3.dll": "modloader/Trainer/trainer-re3.dll",
            "modloader/GTA 2000/Catalina TV Outfit/mod.xml": "modloader/Beta Cast/Catalina TV Outfit/mod.xml",
            "profiles/GTA III Beta Story/claude/a.dff": "modloader/Beta Claude/Outfits/a.dff",
            "modloader/Oicho-Kabu Casino/casino.dff": "modloader/City & Roads/Oicho-Kabu Casino/casino.dff",
            "modloader/shared/Classic Wheels/Dark Wheels/variants/GTA III Beta/texture-overlays/models/misc.txd":
                "modloader/Beta Vehicles/Dark Wheels/variants/Beta/texture-overlays/models/misc.txd",
            HOST: "re3.exe",
            "runtime/re3/modloader.asi": "modloader.asi",
            "runtime/re3/OpenAL32.dll": "OpenAL32.dll",
            "runtime/re3/models/menu.txd": DATA + "resources/models/menu.txd",
            "runtime/re3/modloader/.data/plugins/gta3/std.fx.dll": DATA + "plugins/gta3/std.fx.dll",
        }.items():
            self.assertEqual(destination(source, routes), expected)
        with self.assertRaises(ValueError):
            destination("modloader/shared/Unknown/mod.xml", routes)
        self.assertTrue({"vcruntime140.dll", "msvcp140.dll", "vcruntime140_1.dll",
                         "msvcp140_codecvt_ids.dll", "ModLoaderMenu.dll"} <= OMIT)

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
