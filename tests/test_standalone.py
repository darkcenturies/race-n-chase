from pathlib import Path
import re
import struct
import tempfile
import unittest
from unittest.mock import patch
import json
from mods.open_beta import source, additions
from tools.open_beta.verify import HOST, digest

from mods.open_beta.build import LAUNCH, SOURCE, DATA, GROUPS, OMIT, check_mod_files, destination, layout
from mods.open_beta.recipes import Recipes, spans


class StandaloneTests(unittest.TestCase):
    def test_footer_mounts_transparent_trailer_logo(self):
        from mods.open_beta.build import MENU_LOGO
        self.assertEqual(destination(MENU_LOGO, {}), "engine/resources/models/race-n-chase.png")
        png = (SOURCE / "race-n-chase.png").read_bytes()
        self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(struct.unpack_from(">IIBB", png, 16), (150, 136, 8, 6))

    def test_menu_version_follows_pack_even_with_the_same_engine(self):
        from mods.open_beta.build import player_version, version_file
        guide = (SOURCE / "Read Me.txt").read_bytes()
        current = player_version(guide)
        footer = Path(__file__).resolve().parents[1] / "src/engine/integration/ReleaseFooter.h"
        alphabet = re.search(r'strspn\(release, "([^"]+)"', footer.read_text()).group(1)
        self.assertFalse(set(current) - set(alphabet))
        for label in ("1.0", "1.0-R9", "1.0-R10", "1.1-RC1", "1.1-RC10", "1.1", "1.1.1-R2"):
            self.assertFalse(set(label) - set(alphabet), label)
            changed = guide.replace(current.encode(), label.encode())
            self.assertEqual(player_version(changed), label)
            self.assertEqual(version_file(label), ("Version: Open Beta " + label + "\r\n").encode())
        for bad in (b"1.0~r~", b"1.0-R0", b"1.0-R", b"1.1-RC0", b"1.1-RC01", b"1.1-RC",
                    b"1.1-rc1", b"1.1-RC1-R2", b"1.1-RC1000000", b"1.01-RC1", b"1.1-RC\xff",
                    b"111111.222222.333333-RC1", b"1." + b"2" * 24, b""):
            with self.assertRaisesRegex(ValueError, "Open Beta release"):
                player_version(guide.replace(current.encode(), bad))

    def test_development_base_accepts_candidate_release_tags(self):
        from tools.open_beta import development
        prefix = "open-beta-win64-1.1-"
        # Stop at the next validation step, before reading git or an installation.
        with self.assertRaisesRegex(ValueError, "source commit"):
            development.record(None, prefix + "RC1", "", "")
        for bad in ("RC", "RC0", "RC01", "RC1-R2", "RC1000000", "rc1"):
            with self.assertRaisesRegex(ValueError, "base tag"):
                development.record(None, prefix + bad, "", "")

    def test_only_referenced_files_in_approved_folders(self):
        from xml.etree import ElementTree as ET
        from mods.open_beta import build, redux
        layout = ET.Element("layout")
        for group in GROUPS:
            ET.SubElement(layout, "mod", name=group.split(" / ")[-1])
        ET.SubElement(layout, "file", src="modloader/Trainer/keys.ini")
        ET.SubElement(layout, "native", path="modloader/Trainer/trainer-re3.dll")
        recipes = ET.fromstring('<assets><file><sample path="modloader/Sound Effects/one.wav"/></file></assets>')
        files = set(LAUNCH) | set(build.TABLES) | {
            "Read Me.txt", "credits.txt", "rnc.exe", "race-n-chase.ini", "re3.pdb",
            "engine/Beta-defaults.ini", "engine/Flac.dll", "engine/import.bin", "engine/layout.gz",
            "engine/recipes.gz", "engine/profiles/open-beta-menu.tsv", "bass64.dll",
            "modloader/City & Roads/locations.dat", "modloader/Beta Credits/team.txt",
            "cleo_redux64.asi", "cleo/LICENSE.txt", "cleo/.config/manifest.json", "modloader/Trainer/keys.ini",
            "modloader/Trainer/trainer-re3.dll", "modloader/Sound Effects/one.wav"}
        files.update("cleo/cleo_plugins/" + name for name in redux.PLUGINS)
        files.update("cleo/.config/" + name + ".json" for name in redux.DEFINITIONS)
        build.check_payload(files, layout, recipes)
        for path in ("modloader/City & Roads/locations.dat", "modloader/Beta Credits/team.txt", "engine/profiles/open-beta-menu.tsv",
                     "modloader/Trainer/test.ini", "engine/dev.txt", "cleo/test.js",
                     "modloader/Sound Effects/one.wav", "modloader/Vehicle Dynamics/VehicleDynamics.ini"):
            with self.assertRaisesRegex(ValueError, "Unreferenced or missing"):
                build.check_payload(files ^ {path}, layout, recipes)
        ET.SubElement(layout, "mod", name="Preview")
        with self.assertRaisesRegex(ValueError, "registration"):
            build.check_payload(files, layout, recipes)

    def test_redux_command_definitions_preserve_host_and_signatures(self):
        from mods.open_beta import redux
        with tempfile.TemporaryDirectory() as work:
            cache = Path(work)
            commands = [
                {"id": "0AAC", "versions": ["1.0", "1.1"], "num_params": 3},
                {"id": "0000"}, {"id": "0050", "versions": ["1.0"]},
            ]
            original = {"meta": {"version": "0.396"}, "extensions": [{"commands": commands}]}
            game = cache / "gta3.json"
            game.write_text(json.dumps(original))
            unknown = cache / "unknown_x64.json"
            unknown.write_bytes(b"{}")
            with patch.object(redux, "DEFINITIONS", {"gta3": digest(game), "unknown_x64": digest(unknown)}):
                result = redux.definitions(cache)
                self.assertEqual(json.loads(game.read_bytes()), original)
                commands[0]["versions"] = ["1.0"]
                self.assertEqual(json.loads(result["cleo/.config/gta3.json"]), original)
                self.assertEqual(result["cleo/.config/unknown_x64.json"], b"{}")
                self.assertEqual(json.loads(result["cleo/.config/manifest.json"]), {"host": "re3"})
                game.write_bytes(b"changed")
                with self.assertRaisesRegex(ValueError, "Unverified command definitions"):
                    redux.definitions(cache)

    def test_only_public_native_mods_are_packaged(self):
        self.assertNotIn("pixelgfx", source.PAYLOADS.values())
        self.assertFalse(any("ProjectedShadows" in path for path in source.PAYLOADS))
        with self.assertRaisesRegex(ValueError, "Unassigned mod file"):
            destination("modloader/shared/PixelGFX/PixelGFX.ini", layout())

    def test_profile_names_match_icon_setup(self):
        self.assertEqual(LAUNCH, {
            "Demo.lnk": "--demo",
            "GTA III Beta.lnk": "--story",
        })
        routes = [line.split("\t") for line in (SOURCE / "data/launcher.tsv").read_text(encoding="utf-8").splitlines()
                  if line.startswith("route\t")]
        self.assertEqual({row[3]: row[1] for row in routes if row[4] == "1"}, LAUNCH)

    def test_source_bundle_requires_all_compiled_targets(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            binaries = source.binaries(path)
            self.assertEqual(len(binaries), 10 + len(source.PAYLOADS))
            for name in source.PAYLOADS:
                self.assertEqual(binaries[name], path / "engine/src/Release" / Path(name).name)
            self.assertEqual(binaries[HOST], path / "engine/src/Release/re3.exe")
            archive = path / "assets"
            archive.write_bytes(b"fixture")
            (path / "source-lock.json").write_text(json.dumps({"archive": digest(archive), "host": "old"}))
            for name, file in binaries.items():
                file.parent.mkdir(parents=True, exist_ok=True)
                file.write_bytes(name.encode())
            symbols = binaries[HOST].with_suffix(".pdb")
            symbols.write_bytes(b"symbols")
            tree = path / "source"
            core = tree / "engine/src/core"
            core.mkdir(parents=True)
            (path / "CMakeCache.txt").write_text("RNC_QA:BOOL=OFF\nRNC_WITH_LAUNCHER:BOOL=ON\n"
                                                  "RNC_BUILD_MODLOADER:BOOL=ON\nRNC_BUILD_MODS:BOOL=ON\n")
            receipt = tree / "Port Sources.json"
            receipt.write_text(json.dumps(dict(target="player", integrated_beta=True)))
            commit = "1" * 40
            with patch.object(source, "HERE", path), patch.object(source, "revision", return_value=commit), \
                    patch.object(source, "verify_re3_release") as scan:
                source.record(path, commit)
                control = core / "VerifySlots.inc"
                control.touch()
                with self.assertRaisesRegex(ValueError, "test controller"):
                    source.inputs(path, archive)
                control.unlink()
                with self.assertRaisesRegex(ValueError, "target mismatch"):
                    source.inputs(path, archive, target="qa")
                files, player = source.inputs(path, archive)
                self.assertEqual(files[HOST], binaries[HOST])
                scan.assert_called_with(binaries[HOST], player)
                symbols.write_bytes(b"wrong")
                with self.assertRaisesRegex(ValueError, "symbols changed"):
                    source.inputs(path, archive)
                symbols.write_bytes(b"symbols")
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
        ini = additions.preset((source.ROOT / "mods/open_beta/profiles/Beta.ini").read_bytes()).decode()
        selected = ini.split("[Profiles.Beta.IncludeMods]")[1].split("[")[0].splitlines()
        for item in items.values():
            self.assertEqual(selected.count(item["id"]), 1)
        self.assertIn("extended-manual-reload", selected)
        self.assertIn("sport-rims", selected)
        self.assertNotIn("dark-wheels", selected)
        self.assertIn("dark-wheels", ini.split("[Profiles.Beta.PausedMods]")[1].split("[")[0].splitlines())
        with tempfile.TemporaryDirectory() as temp:
            with self.assertRaises(FileNotFoundError):
                additions.files(Path(temp))

    def test_bedford_road_requires_the_paired_frontage_and_bounds(self):
        from xml.etree import ElementTree as ET
        from mods.open_beta import build
        manifest = ET.Element("layout")
        base = json.loads((SOURCE / "baseline/manifest.json").read_bytes())
        expected = {}
        for name, value in (build.BEDFORD_ROAD | build.BEDFORD_INPUTS).items():
            path = build.BEDFORD + name
            if name in build.BEDFORD_ROAD:
                self.assertEqual(value, base[path])
            if path in build.avenue.INPUTS:
                self.assertEqual(build.avenue.INPUTS[path], value)
                with self.assertRaisesRegex(ValueError, "Unexpected Bedford"):
                    build.avenue.repair(path, b"wrong revision")
                value = build.avenue.OUTPUTS[path]
            src = destination(path, layout())
            self.assertTrue(src.startswith("modloader/City & Roads/Bedford Avenue E3/"))
            expected[Path(src)] = value
            ET.SubElement(manifest, "file", path=path, src=src, sha=value)
        preset = (SOURCE / "profiles/Beta.ini").read_text().splitlines()
        self.assertIn("beta-bedford-avenue-e3=100", preset)
        self.assertIn("beta-mixed-lighting=85", preset)
        self.assertEqual(preset.count("torrington-early-hq=100"), 1)
        with patch.object(build, "digest", side_effect=expected.__getitem__):
            build.check_bedford(Path(), manifest)
            for row in list(manifest):
                manifest.remove(row)
                with self.assertRaisesRegex(ValueError, "Bedford"):
                    build.check_bedford(Path(), manifest)
                manifest.append(row)
            manifest[-1].set("sha", base[build.BEDFORD + build.COURT])
            with self.assertRaisesRegex(ValueError, "Bedford"):
                build.check_bedford(Path(), manifest)

    def test_bedford_only_extends_shop_side_of_pavement(self):
        import struct
        from mods.open_beta import bedford
        from mods.open_beta.recipes import digest as sha
        road = bytes(11112)
        sector = bytes(18804)
        with patch.dict(bedford.INPUTS, {bedford.ROAD: sha(road), bedford.SECTOR: sha(sector)}):
            mesh = bedford.close_frontage(road)
            collision = bedford.close_walk(sector)
        changes = [i for i in range(75) if mesh[4088+12*i:4100+12*i] != bytes(12)]
        self.assertEqual(changes, list(bedford.FRONT_EDGE))
        for i in changes:
            x, y, z = struct.unpack_from("<3f", mesh, 4088+12*i)
            self.assertAlmostEqual(x, -.015)
            self.assertAlmostEqual(y, .002 if i == 68 else 0)
            self.assertAlmostEqual(z, .002)
        # Neither the previous road nor the adjacent office records may change.
        self.assertEqual(collision[:16344], sector[:16344])
        self.assertEqual(collision[16676:], sector[16676:])
        for index, value in ((0, 4.984375), (6, -35.015625)):
            self.assertEqual(struct.unpack_from("<f", collision, 16344+88+12*index)[0], value)

    def test_generic_junction_preserves_previous_curve_and_curb(self):
        import struct
        from mods.open_beta import road_seams
        from mods.open_beta.recipes import digest as sha
        sector = bytes(49392 + 944)
        curve = b"existing curve"
        expected = bytearray(944)
        struct.pack_into("<2f", expected, 88, -15, 10)
        struct.pack_into("<2f", expected, 100, -15, -15)
        struct.pack_into("<f", expected, 128, -15)
        with patch.object(road_seams, "curve", return_value=curve), \
                patch.object(road_seams, "JUNCTION_SHA", sha(bytes(944))), \
                patch.object(road_seams, "OUTPUT", sha(curve + expected)):
            self.assertEqual(road_seams.generic_roads(sector), curve + expected)

    def test_portland_near_and_far_meshes_collision_and_water(self):
        from xml.etree import ElementTree as ET
        from mods.open_beta import build, callahan, portland, road_seams
        manifest = ET.Element("layout")
        base = json.loads((SOURCE / "baseline/manifest.json").read_bytes())
        inputs = {portland.HARWOOD: portland.TERRAIN}
        inputs.update({name: sha for name, (_, sha) in portland.COLLISION.items()})
        inputs.update({name: row[3] for name, row in callahan.WALL.items()})
        inputs[callahan.STREETS] = callahan.OVERLAY
        inputs.update(portland.SHORE)
        inputs[portland.COURT] = portland.COURT_INPUT
        inputs.update(portland.park_edges.INPUTS)
        base.update(additions.LOCK["assets"])
        inputs.update(portland.added_roofs.INPUTS)
        inputs.update(portland.added_roofs.TOWER_INPUTS)
        inputs.update(portland.hospital_roofs.INPUTS)
        inputs.update(portland.stair_details.INPUTS)
        inputs.update(road_seams.INPUTS)
        self.assertEqual(inputs.keys(), portland.OUTPUTS.keys())
        self.assertEqual(len(inputs), 30)
        expected = {}
        for path, sha in inputs.items():
            if path != callahan.STREETS:  # Southwest layer is edited by Chinatown first.
                self.assertEqual(sha, base[path])
            with self.assertRaisesRegex(ValueError, "Unexpected"):
                portland.repair(path, b"wrong revision", lambda _: b"")
            src = destination(path, layout())
            folder = "World Appearance/Beta Water" if path in portland.SHORE else "City & Roads"
            if path == portland.park_edges.CANOPY:
                folder = "Canopy Shadows"
            self.assertTrue(src.startswith("modloader/" + folder + "/"))
            expected[Path(src)] = portland.OUTPUTS[path]
            ET.SubElement(manifest, "file", path=path, src=src, sha=portland.OUTPUTS[path])
        with patch.object(build, "digest", side_effect=expected.__getitem__):
            build.check_map_files(Path(), manifest, portland.OUTPUTS)
            for row in manifest:
                path = row.get("path")
                if path == portland.stair_details.TENEMENT:
                    # Reject the trial mesh with two copies of the detailed rails.
                    self.assertEqual(portland.OUTPUTS[path], inputs[path])
                    row.set("sha", "9f3abc67ea733c17a10a7d73ebf6caef585cae7c0dd9a4452cd9d57c95e43d6f")
                else:
                    row.set("sha", inputs[path])
                with self.assertRaisesRegex(ValueError, "map file"):
                    build.check_map_files(Path(), manifest, portland.OUTPUTS)
                row.set("sha", portland.OUTPUTS[path])

    def test_park_path_keeps_the_slope_and_has_a_clear_exit(self):
        from mods.open_beta import park_path
        # Two mirrored strips of path, with a crest between the ends.
        vertices = [((0, 0, 0), (0, 0), (90, 90, 90, 255))] * 746
        for y, row in enumerate(((212, 376, 312), (210, 374, 3), (370, 375, 2))):
            for x, i in enumerate(row):
                vertices[i] = ((11+x, y, int(y == 1)), *vertices[i][1:])
        for i in (667, 666, 669, 670):
            vertices[i] = ((9, 0, 0), *vertices[i][1:])
        path = [(370, 210, 374), (370, 374, 375), (212, 376, 374), (374, 210, 212),
                (375, 3, 2), (375, 374, 3), (376, 312, 3), (3, 374, 376)]
        groups = [[] for _ in range(7)]
        groups[0] = [(1, 2, 3)] * 233 + path
        groups[4] = [(1, 2, 3)] * 24
        park_path._bend(vertices, groups)
        park_path._opening(vertices, groups)
        self.assertEqual(len(groups[0]), 233)
        self.assertEqual(len(groups[1]), 8)
        for old, new in zip(path, groups[1]):
            for i, j in zip(old, new):
                self.assertEqual(vertices[i][0], vertices[j][0])
                self.assertNotEqual(i, j)
                self.assertEqual(vertices[j][1][1] > .5, i in (375, 374, 376))
        self.assertEqual(len(groups[4]), 20)
        for tri in groups[4]:
            xs = [vertices[i][0][0] for i in tri]
            self.assertTrue(max(xs) < 11 or min(xs) > 13)

    def test_court_markings_stay_inside_the_slab_and_follow_its_slope(self):
        from mods.open_beta import park
        for cx, cy, height, left, right in ((-9.605, -1.7035, -1.324020, -16.98, -1.75),
                                            (14.337, -2.1145, -1.305023, 7.45, 22.66)):
            vertices, groups = [], [[] for _ in range(9)]
            park._lines(vertices, groups, cx, cy, height)
            self.assertEqual(len(groups[park.CONCRETE]), 4)
            self.assertTrue(groups[park.STRIPE])
            self.assertFalse(groups[park.CIRCLE])
            for a, b, c in groups[park.STRIPE]:
                (x, y, _), (u, v, _), (p, q, _) = [vertices[i][0] for i in (a, b, c)]
                self.assertGreater((u-x)*(q-y) - (v-y)*(p-x), 0)
            for i in {i for tri in groups[park.STRIPE] for i in tri}:
                (x, y, z), (u, _), _ = vertices[i]
                self.assertTrue(left < x < right and abs(y-cy) < 12)
                self.assertTrue(.12 < u < .49)
                self.assertAlmostEqual(z+.003806*x+.008596*y-height, .012)

    def test_court_bank_faces_follow_the_grass_edge_in_both_lists(self):
        from mods.open_beta import portland
        from mods.open_beta.callahan import chunk, get
        from mods.open_beta.recipes import digest as sha
        from collections import Counter

        # A synthetic court with the five edge vertices in their source slots.
        n = 113
        edge = (81, 80, 112, 59, 61)
        vertices = bytearray(n * 12)
        for i, y in zip(edge, (10.648, 4.974, 3.821, -1.280, -11.163)):
            struct.pack_into("<3f", vertices, 12*i, 25.147, y, -1.348)
        geom = (struct.pack("<4I", 0x1006e, 1, n, 1) + bytes(12) + bytes(range(n))*4 +
                bytes(8*n) + struct.pack("<4H", 1, 0, 0, 2) + bytes(24) + vertices)
        bins = struct.pack("<10I", 0, 2, 3, 3, 0, 0, 1, 2, 0, 1)
        geo = chunk(1, geom) + chunk(8, b"materials") + chunk(3, chunk(0x50e, bins))
        data = chunk(16, chunk(26, chunk(15, geo)))
        with patch.object(portland, "COURT_INPUT", sha(data)):
            result = get(portland.court_bank(data), 16, 26, 15)
        self.assertEqual(get(result, 8), b"materials")
        out = get(result, 1)
        self.assertEqual(struct.unpack_from("<4I", out), (0x1006e, 7, n+3, 1))
        start = 28 + (n+3)*12
        faces = [(a, b, c) for b, a, slot, c in
                 struct.iter_unpack("<4H", out[start+8:start+56]) if slot == 1]
        self.assertEqual(len(faces), 6)
        self.assertEqual(get(result, 3, 0x50e), struct.pack("<10I", 0, 2, 21, 3, 0, 0, 1, 2, 18, 1)
                         + b"".join(struct.pack("<3I", *f) for f in faces))
        points = list(struct.iter_unpack("<3f", out[start+56+24:]))
        self.assertEqual(out[start+56+24:][:12*n], vertices)
        edges = Counter()
        for face in faces:
            (x,y,z), (u,v,w), (r,s,t) = (points[i] for i in face)
            self.assertLess((v-y)*(t-z) - (w-z)*(s-y), 0)  # west
            self.assertGreater((u-x)*(s-y) - (v-y)*(r-x), 0)  # up
            edges.update(tuple(sorted(pair)) for pair in zip(face, face[1:]+face[:1]))
        outline = edge + (n+2, n+1, n, edge[0])
        self.assertEqual({e for e, count in edges.items() if count == 1},
                         {tuple(sorted(pair)) for pair in zip(outline, outline[1:])})
        self.assertEqual(max(edges.values()), 2)

    def test_new_street_repair_providers(self):
        from mods.open_beta import road_seams
        base = json.loads((SOURCE / "baseline/manifest.json").read_bytes())
        self.assertNotIn(road_seams.OVERLAY, base)
        self.assertEqual(destination(road_seams.OVERLAY, layout()),
                         "modloader/City & Roads/Bedford Avenue E3/collision-overlays/models/coll/generic.col")
        with self.assertRaisesRegex(ValueError, "rd_Road2B50s"):
            road_seams.curve(b"wrong sector")
        with self.assertRaisesRegex(ValueError, "TJunction22"):
            road_seams.generic_roads(b"wrong sector")
        with self.assertRaisesRegex(ValueError, "Campus South"):
            road_seams.finish_campus(b"wrong revision")
        self.assertNotIn(road_seams.WALL, base)
        self.assertEqual(destination(road_seams.WALL, layout()),
                         "modloader/City & Roads/Mixed Lighting/indncoast6.dff")
        with self.assertRaisesRegex(ValueError, "seawall"):
            road_seams.seawall6(b"wrong revision")

    def test_harwood_seawall_reconstructs_only_seven_heights(self):
        import struct
        from xml.etree import ElementTree as ET
        from mods.open_beta import road_seams as roads
        from mods.open_beta.recipes import digest as sha
        stock = bytearray(8192)
        expected = bytearray(stock)
        for i in (121, 125, 131, 132, 139, 143, 149):
            struct.pack_into("<f", expected, 3177 + 12*i + 8, -.12 if i in (131, 132, 139) else -.015)
        recipes = Recipes.__new__(Recipes)
        recipes.xml = ET.Element("assets")
        recipes.sources = {"models/gta3.img": stock}
        recipes.offsets, recipes.literal, recipes.pool = {}, bytearray(), bytearray()
        dest = destination(roads.WALL, layout())
        with patch.multiple(roads, WALL_START=0, WALL_STOCK=sha(stock), WALL_SHA=sha(expected)):
            roads.add_seawall(recipes, dest, self.fail)
            with self.assertRaisesRegex(ValueError, "seawall"):
                roads.add_seawall(recipes, dest, self.fail)
        row, = recipes.xml.findall("file")
        self.assertEqual(row.get("install"), dest)
        self.assertEqual(sum(int(p.get("size")) for p in row.findall("literal")), 28)
        actual = bytearray()
        for part in row:
            source = recipes.pool if part.tag == "literal" else recipes.sources[part.get("source")]
            start = int(part.get("start"))
            actual.extend(source[start:start + int(part.get("size"))])
        self.assertEqual(actual, expected)

    def test_feature_folders(self):
        routes = layout()
        folders = {target.split("/")[1] for target in routes.values()}
        self.assertEqual(folders | {"Skip Startup Videos","Scenery LODs"}, {g.split(" / ")[-1] for g in GROUPS})
        self.assertEqual(len(folders), 54)
        self.assertTrue(folders.isdisjoint({"GTA 2000", "GTA III Beta", "GTA III Beta Story", "shared",
                                            "Vehicle Dynamics"}))
        for source, expected in {
            "modloader/shared/Trainer/trainer-re3.dll": "modloader/Trainer/trainer-re3.dll",
            "modloader/GTA 2000/Catalina TV Outfit/mod.xml": "modloader/Beta Cast/Catalina TV Outfit/mod.xml",
            "profiles/GTA III Beta Story/claude/a.dff": "modloader/Beta Claude/Outfits/a.dff",
            "modloader/Oicho-Kabu Casino/casino.dff": "modloader/City & Roads/Oicho-Kabu Casino/casino.dff",
            "modloader/shared/Classic Wheels/Dark Wheels/variants/GTA III Beta/texture-overlays/models/misc.txd":
                "modloader/Beta Vehicles/Dark Wheels/variants/Beta/texture-overlays/models/misc.txd",
            HOST: "rnc.exe",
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
        self.assertIn("modloader/Skip Startup Videos/SkipStartupVideos.asi", source.PAYLOADS)
        self.assertIn("modloader/Scenery LODs/SceneryLODs.asi", source.PAYLOADS)
        names = {"modloader/" + group.split(" / ")[-1] + "/Read Me.txt" for group in GROUPS}
        names.add(DATA + "Flac.dll")
        with self.assertRaisesRegex(ValueError, "Missing native mod"):
            check_mod_files(names)
        names.update(source.PAYLOADS)
        with self.assertRaisesRegex(ValueError, "Missing mod implementation"):
            check_mod_files(names)
        names.update("modloader/" + group.split(" / ")[-1] + "/asset.dff" for group in GROUPS)
        check_mod_files(names)
        for path in ("PixelGFX/PixelGFX.ini", "PixelGFX/PixelGFX.asi", "PixelGFX/ProjectedShadows.asi",
                     "Vehicle Dynamics/VehicleDynamics.ini", "Vehicle Dynamics/VehicleDynamics.asi"):
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, "unexpected archived mod folder"):
                check_mod_files(names | {"modloader/" + path})
        check_mod_files(names | {"modloader/Trainer/trainer-re3.dll"})
        with self.assertRaisesRegex(ValueError, "Unexpected native mod provider"):
            check_mod_files(names | {"modloader/Beta HUD/other.ASI"})
        for path in source.PAYLOADS:
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, "Missing native mod"):
                check_mod_files(names - {path})

    def test_copy_members_keep_absolute_and_relative_positions(self):
        from xml.etree import ElementTree as ET
        from mods.open_beta.recipes import digest as sha

        # Deliberately unsorted, with a zero-length placeholder like classic GTA III.
        index = b"".join(struct.pack("<II24s", *row) for row in [
            (2, 1, b"Door.DFF"), (1, 0, b"unused"), (0, 2, b"YARD.TXD")])
        image = bytes(range(256)) * 16 + b"B" * 2048
        recipes = Recipes.__new__(Recipes)
        recipes.sources = {"models/gta3.img": image, "models/gta3.dir": index, "data/main.scm": b"scm",
                           "data/particle.cfg": b"abcdef", "data/PARTICLE.CFG": b"abcdef"}
        recipes.xml = ET.fromstring("""
            <assets><file>
                <copy source="models/gta3.img" start="4096" size="128"/>
                <copy source="data/particle.cfg" start="0" size="2"/>
                <copy source="models/gta3.img" start="3000" size="1096"/>
                <copy source="data/PARTICLE.CFG" start="2" size="4"/>
            </file></assets>""")
        recipes.write_sources()
        self.assertEqual(recipes.xml.get("validation"), "outputs")
        sources = recipes.xml.findall("source")
        self.assertEqual(len(sources), 4)
        for node in sources:
            path = node.get("path")
            self.assertEqual(node.attrib, {"path": path, "sha": sha(recipes.sources[path])})
        door, first, yard, second = recipes.xml.findall("file/copy")
        repacked = image[4096:] + image[:4096]
        for part, name, start, offset in [(door, "door.dff", 4096, 0), (yard, "yard.txd", 3000, 3000)]:
            self.assertEqual((part.get("member"), part.get("start"), part.get("offset")),
                             (name, str(start), str(offset)))
            moved = {"door.dff": 0, "yard.txd": 2048}[part.get("member")] + int(part.get("offset"))
            length = int(part.get("size"))
            self.assertEqual(repacked[moved:moved + length], image[start:start + length])
        for part in (first, second):
            self.assertEqual(part.get("source"), "data/particle.cfg")
            self.assertEqual(set(part.attrib), {"source", "start", "size"})

    def test_image_copy_must_fit_one_unambiguous_member(self):
        from xml.etree import ElementTree as ET
        from mods.open_beta.recipes import bind_members

        first = struct.pack("<II24s", 1, 1, b"model.dff")
        second = struct.pack("<II24s", 2, 1, b"other.dff")
        for directory, start, size in [
            (first + second, 4000, 97),  # crosses into another member
            (first, 0, 1), (first, 4096, 1), (first, 2048, 0),
            (first + struct.pack("<II24s", 2, 1, b"MODEL.DFF"), 2048, 1),
            (first + struct.pack("<II24s", 1, 1, b"overlap.dff"), 2048, 1),
            (first + b"bad", 2048, 1),
        ]:
            with self.subTest(directory=directory, start=start, size=size), self.assertRaises(ValueError):
                bind_members([ET.Element("copy", start=str(start), size=str(size))], directory, 6144)
        direct = ET.Element("copy", start="2051", length="3")
        bind_members([direct], first, 4096, size_attr="length")
        self.assertEqual((direct.get("member"), direct.get("offset")), ("model.dff", "3"))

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
            saved = {}
            for name in ("Story", "Campus"):
                node = recipes.xml[-1]
                recipes.publish(node, f"modloader/{name}/main.scm", saved.__setitem__)
                self.assertEqual(node.get("install"), f"modloader/{name}/main.scm")
                if name == "Story":
                    self.assertTrue(recipes.encode("mod/files/data/main.scm", "campus", edited))
            recipes.write(root, saved.__setitem__)
            self.assertEqual(saved, {"engine/import.bin": b"introedited"})
            self.assertFalse(recipes.xml.findall(".//patch"))
            self.assertEqual([x.get("start") for x in recipes.xml.findall("file/literal")],
                             ["0", "5", "0", "5"])
