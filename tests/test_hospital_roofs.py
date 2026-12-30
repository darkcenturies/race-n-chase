"""Check hospital deck materials and lighting without game assets."""
import json
import struct
import unittest
from unittest.mock import patch

from mods.open_beta import build, hospital_roofs as roofs
from mods.open_beta.callahan import chunk, get
from mods.open_beta.recipes import digest


def hospital(heights, shared=False):
    # Keep one tarmac face and one wall face outside the deck selection.
    points = [(0, 0, 0), (12, 0, 0), (12, 12, 0), (0, 0, 8)]
    faces = [(0, 1, 2, 0), (0, 1, 4 if shared else 3, 1)]
    for z in heights:
        j = len(points)
        points.extend(((0, 0, z), (12, 0, z), (12, 12, z), (0, 12, z)))
        faces.extend(((j, j+1, j+2, 1), (j, j+2, j+3, 1)))
    geom = struct.pack("<4I", 0x1002c, len(faces), len(points), 1) + bytes(12)
    geom += bytes((0, 0, 0, 127)) * len(points)
    geom += struct.pack("<ff", .25, .75) * len(points)
    geom += b"".join(struct.pack("<4H", b, a, slot, c) for a, b, c, slot in faces)
    geom += bytes(24) + b"".join(struct.pack("<3f", *p) for p in points)
    bins = struct.pack("<8I", 0, 2, 3 * len(faces), 3, 0, 0, 1, 2)
    bins += struct.pack("<2I", 3 * (len(faces) - 1), 1)
    bins += b"".join(struct.pack("<3I", *f[:3]) for f in faces[1:])
    ext = chunk(0x50e, bins) + chunk(261, b"preserved")
    geo = chunk(1, geom) + chunk(8, b"original materials") + chunk(3, ext)
    return chunk(16, chunk(26, chunk(15, geo)) + chunk(20, b"atomic"))


class HospitalRoofTests(unittest.TestCase):
    def test_only_the_two_reviewed_hospital_models_are_accepted(self):
        baseline = json.loads((build.SOURCE / "baseline/manifest.json").read_bytes())
        self.assertEqual(roofs.INPUTS, {p: baseline[p] for p in (roofs.NEAR, roofs.FAR)})
        self.assertEqual(roofs.OUTPUTS.keys(), roofs.INPUTS.keys())
        self.assertEqual([len(roofs.DECKS[n]) for n in (roofs.NEAR, roofs.FAR)], [5, 10])
        for path in (*roofs.INPUTS, "hospital_ind.dff"):
            with self.assertRaisesRegex(ValueError, "input"):
                roofs.repair(path, b"changed", None)

    def test_preserve_other_surfaces_and_move_both_coplanar_lod_faces(self):
        for name, copies in ((roofs.NEAR, 1), (roofs.FAR, 2)):
            levels = (91, 82, 74) * copies
            data = hospital((21, 15, 7) * copies)
            decks = tuple(range(2, 2 + len(levels) * 2, 2))
            with self.subTest(name=name), patch.dict(roofs.DECKS, {name: decks}), \
                    patch.dict(roofs.INPUTS, {name: digest(data)}):
                with self.assertRaisesRegex(ValueError, "output"):
                    roofs.repair(name, data, None)
                expected = digest(roofs._finish(name, data))
                with patch.dict(roofs.OUTPUTS, {name: expected}):
                    result = roofs.repair(name, data, None)
                self.assertEqual(len(result), len(data))
                self.assertEqual(get(result, 16, 20), b"atomic")
                geo = get(result, 16, 26, 15)
                self.assertEqual(get(geo, 8), b"original materials")
                self.assertEqual(get(geo, 3, 261), b"preserved")
                geom = bytearray(get(data, 16, 26, 15, 1))
                uv = 28 + 16 * (1 + len(levels))
                faces = 28 + 48 * (1 + len(levels))
                total = 6 * (1 + len(levels))
                bins = struct.pack("<8I", 0, 2, total, total - 3, 0, 0, 1, 2)
                for i, level in enumerate(levels, 1):
                    j = 4 * i
                    geom[28+4*j:44+4*j] = bytes((level, level, level, 127)) * 4
                    struct.pack_into("<8f", geom, uv + 8*j, 0, -0., 1, -0., 1, -1, 0, -1)
                    for offset in (4, 12):
                        struct.pack_into("<H", geom, faces + 16*i + offset, 0)
                    bins += struct.pack("<6I", j, j+1, j+2, j, j+2, j+3)
                bins += struct.pack("<5I", 3, 1, 0, 1, 3)
                self.assertEqual(get(geo, 1), geom)
                self.assertEqual(get(geo, 3, 0x50e), bins)

    def test_shared_wall_vertices_are_rejected(self):
        with patch.dict(roofs.DECKS, {roofs.NEAR: (2,)}):
            with self.assertRaisesRegex(ValueError, "vertices"):
                roofs._finish(roofs.NEAR, hospital([21], shared=True))
