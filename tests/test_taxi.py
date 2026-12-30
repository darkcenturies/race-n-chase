"""Synthetic DFF array checks. No imported vehicle geometry is required."""
import json
import math
import struct
import unittest
from unittest.mock import patch

from mods.open_beta import build, taxi
from mods.open_beta.recipes import digest


class TaxiTests(unittest.TestCase):
    def test_only_the_locked_beta_taxi(self):
        manifest = json.loads((build.SOURCE / "baseline/manifest.json").read_bytes())
        self.assertEqual(manifest[taxi.MODEL], taxi.INPUT)
        self.assertEqual(build.destination(taxi.MODEL, build.layout()),
                         "modloader/Beta Vehicles/E3 Alpha Taxi/taxi.dff")
        with self.assertRaisesRegex(ValueError, "Unexpected E3 Alpha Taxi model"):
            taxi.repair(b"custom taxi")

    def test_both_damaged_panels_keep_their_edges_and_plate(self):
        # A synthetic horizontal sequence, with a different height per LOD.
        data = bytearray(76000)
        for level, (_, intact) in enumerate(taxi.PAIRS):
            for i in range(36):
                x = (-.8, -.37, .37, .8)[i % 4]
                if 16 <= i < 20:
                    x = (i - 17.5) * .1
                struct.pack_into("<3f", data, intact + 12*i, x, -1, level)
                struct.pack_into("<3f", data, intact + 12*(36+i), 0, -1, 0)
        with patch.object(taxi, "INPUT", digest(data)), patch.object(
                taxi, "OUTPUT", "401ce7d22ebd4ff4fc2443221ade2084ea6c45a851a2e1e6290894dcb57d6434"):
            result = taxi.repair(data)
        unchanged = bytearray(result)
        for level, (damaged, intact) in enumerate(taxi.PAIRS):
            end = damaged + 36 * 2 * 12
            unchanged[damaged:end] = data[damaged:end]
            plate = []
            for i, j in enumerate(taxi.SHELL + tuple(range(16, 36))):
                x, y, z = struct.unpack_from("<3f", result, damaged + 12*i)
                self.assertEqual(x, struct.unpack_from("<f", data, intact + 12*j)[0])
                normal = struct.unpack_from("<3f", result, damaged + 12*(36+i))
                self.assertAlmostEqual(math.hypot(*normal), 1)
                if i < 16 and (abs(x) > .77 or j in {4, 5, 9, 11}):
                    self.assertEqual(y, -1)
                    self.assertAlmostEqual(z, level)
                if 16 <= i < 20:
                    plate.append((y, z))
                self.assertLessEqual(abs(z - level), .053)
            for axis in zip(*plate):
                a, b, c, d = axis
                self.assertAlmostEqual(a + d, b + c, places=6)
                self.assertGreater(d, a)
        self.assertEqual(unchanged, data)
