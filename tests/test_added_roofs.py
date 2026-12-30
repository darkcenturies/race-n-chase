"""Synthetic flat roof and wall sharing the same original material."""
import json
import struct
import unittest
from unittest.mock import patch

from mods.open_beta import added_roofs as roofs, build
from mods.open_beta.callahan import chunk, chunks, get
from mods.open_beta.recipes import digest


def building(shared=False):
    wall = (3, 4, 0 if shared else 5)
    points = ((0, 0, 8), (6, 0, 8), (6, 6, 8),
              (0, 0, 0), (6, 0, 0), (0, 0, 8))
    data = struct.pack("<4I", 0x1002c, 2, 6, 1) + bytes(12)
    data += bytes((7, 8, 9, 123)) * 6 + struct.pack("<ff", .25, .75) * 6
    data += struct.pack("<8H", 1, 0, 0, 2, 4, 3, 0, wall[2])
    data += bytes(24) + b"".join(struct.pack("<3f", *p) for p in points)
    mats = chunk(1, struct.pack("<Ii", 1, -1)) + chunk(7, b"wall")
    mesh = struct.pack("<11I", 0, 1, 6, 6, 0, 0, 1, 2, *wall)
    ext = chunk(0x50e, mesh) + chunk(261, b"lod")
    geo = chunk(1, data) + chunk(8, mats) + chunk(3, ext)
    return chunk(16, chunk(26, chunk(15, geo)) + chunk(20, b"atomic"))


class AddedRoofTests(unittest.TestCase):
    def test_only_the_five_reviewed_beta_models_are_accepted(self):
        baseline = json.loads((build.SOURCE / "baseline/manifest.json").read_bytes())
        self.assertEqual(len(roofs.INPUTS), 5)
        self.assertEqual(roofs.INPUTS, {p: baseline[p] for p in roofs.INPUTS})
        self.assertEqual(roofs.INPUTS.keys(), roofs.OUTPUTS.keys())
        self.assertEqual(sum(roofs.ROOF_FACES.values()), 64)
        for path in (*roofs.INPUTS, "towerflat.dff"):
            with self.assertRaisesRegex(ValueError, "input"):
                roofs.repair(path, building(), None)

    def test_only_roofs_are_reassigned_in_both_triangle_lists(self):
        data = building()
        original = get(data, 16, 26, 15, 1)
        for name in roofs.INPUTS:
            with self.subTest(name=name), patch.dict(roofs.ROOF_FACES, {name: 1}), \
                    patch.dict(roofs.INPUTS, {name: digest(data)}):
                with self.assertRaisesRegex(ValueError, "output"):
                    roofs.repair(name, data, None)
                expected = digest(roofs._finish(name, data))
                with patch.dict(roofs.OUTPUTS, {name: expected}):
                    result = roofs.repair(name, data, None)
                self.assertEqual(get(result, 16, 20), b"atomic")
                geo = get(result, 16, 26, 15)
                self.assertEqual(get(geo, 3, 261), b"lod")
                self.assertEqual(get(geo, 3, 0x50e), struct.pack(
                    "<13I", 0, 2, 6, 3, 0, 3, 4, 5, 3, 1, 0, 1, 2))
                mats = get(geo, 8)
                self.assertEqual(get(mats, 1), struct.pack("<Iii", 2, -1, -1))
                wall, roof = [v for k, v in chunks(mats) if k == 7]
                self.assertEqual(wall, b"wall")
                flat = name == roofs.FLAT
                texture = b"b26fdc0d5a31740" if flat else b"concrete02_64HV"
                self.assertIn((2, texture + b"\0"), list(chunks(get(roof, 6))))
                expected = bytearray(original)
                level = 138 if flat else 91
                expected[28:40] = bytes((level, level, level, 123)) * 3
                if not flat:
                    struct.pack_into("<6f", expected, 52, 0, -0.0, 1, -0.0, 1, -1)
                struct.pack_into("<H", expected, 104, 1)
                self.assertEqual(get(geo, 1), expected)

    def test_shared_wall_vertices_are_rejected(self):
        with patch.dict(roofs.ROOF_FACES, {roofs.ROW1: 1}):
            with self.assertRaisesRegex(ValueError, "vertices"):
                roofs._finish(roofs.ROW1, building(shared=True))


def tower(donor=False, shift=.064):
    # Split the upper windows at a texture seam. Reverse sample order to
    # ensure the matcher uses position and UVs, not coincidental vertex IDs.
    points = [(0, 0, 0), (1, 0, 0), (0, 0, 1)]
    slots = [0, 4, 4, 6]
    samples = [(i, st, light, p) for i, (st, light) in
               enumerate(((0., 13), (.1, 57), (1., 83), (0., 102))) for p in points]
    if donor:
        samples.reverse()
    data = struct.pack("<4I", 0x1002c, 4, 12, 1) + bytes(12)
    data += b"".join(bytes((light, light, light, 255) if donor else (92, 82, 37, 127))
                     for _, _, light, _ in samples)
    data += b"".join(struct.pack("<2f", st + (.4 if donor and i == 1 else 0.), 0.)
                     for i, st, _, _ in samples)
    for j in range(0, 12, 3):
        data += struct.pack("<4H", j+1, j, slots[samples[j][0]], j+2)
    data += bytes(24) + b"".join(struct.pack("<3f", x + (shift if donor else 0.), y, z)
                                for _, _, _, (x, y, z) in samples)
    mats = chunk(7, b"indmidbrownbrick64".ljust(20, b"\0")) + chunk(7, b"indmidbrwnten128".ljust(20, b"\0"))
    geo = chunk(1, data) + chunk(8, mats) + chunk(3, b"mesh")
    return chunk(16, chunk(26, chunk(15, geo)) + chunk(20, b"atomic"))


class HepburnTowerTests(unittest.TestCase):
    def test_tower_finish_matches_windows_and_preserves_roof_geometry_and_opacity(self):
        data = tower()
        geo = get(roofs._tower_finish(roofs.FLAT, data, tower(True)), 16, 26, 15)
        expected = bytearray(get(data, 16, 26, 15, 1))
        for i in range(9):
            expected[28+4*i:31+4*i] = bytes([(13, 57, 83)[i//3]]) * 3
            if 3 <= i < 6:
                struct.pack_into("<f", expected, 76+8*i, .5)
        self.assertEqual(get(geo, 1), expected)
        self.assertEqual(get(geo, 3), b"mesh")
        self.assertEqual([v.rstrip(b"\0") for _, v in chunks(get(geo, 8))],
                         [b"b26fdc0d5a31740", b"b260433a3e6700d"])

    def test_towers_refuse_unmatched_seams_and_incorrect_classic_references(self):
        with self.assertRaisesRegex(ValueError, "seam"):
            roofs._tower_finish(roofs.FLAT, tower(), tower(True, .07))
        for name in roofs.TOWER_INPUTS:
            with patch.dict(roofs.OUTPUTS if name == roofs.FLAT else roofs.TOWER_INPUTS, {name: digest(tower())}):
                with self.assertRaisesRegex(ValueError, "Classic tower reference"):
                    roofs.tower(name, tower(), lambda key: b"bad")
