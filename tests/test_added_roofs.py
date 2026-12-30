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
