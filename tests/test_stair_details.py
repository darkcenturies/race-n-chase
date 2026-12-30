"""Use synthetic chunks to check the stair repairs without any game assets."""
import json
import struct
import unittest
from unittest.mock import patch

from mods.open_beta import build, stair_details as stairs
from mods.open_beta.recipes import digest


class StairDetailTests(unittest.TestCase):
    def test_require_the_exact_two_reviewed_models(self):
        baseline = json.loads((build.SOURCE / "baseline/manifest.json").read_bytes())
        self.assertEqual(stairs.INPUTS, {name: baseline[name] for name in (stairs.TENEMENT, stairs.PUMP)})
        self.assertEqual(stairs.OUTPUTS.keys(), stairs.INPUTS.keys())
        for name in (*stairs.INPUTS, "unknown.dff"):
            with self.assertRaisesRegex(ValueError, "input"):
                stairs.repair(name, b"changed", None)

    def check_repair(self, name, data, expected):
        with patch.dict(stairs.INPUTS, {name: digest(data)}):
            with self.assertRaisesRegex(ValueError, "output"):
                stairs.repair(name, data, None)
            with patch.dict(stairs.OUTPUTS, {name: digest(expected)}):
                result = stairs.repair(name, data, None)
                self.assertEqual(result, expected)

    def test_tenement_preserves_two_independent_geometry_slots_and_both_atomics(self):
        header = bytearray(368)
        struct.pack_into("<I", header, 4, 11716 - 12)
        struct.pack_into("<I", header, 344, 11568 - 352)
        near, far, atomics = b"N" * 5700, b"F" * 5500, b"A" * 148
        data = bytes(header) + near + far + atomics
        struct.pack_into("<I", header, 4, 11916 - 12)
        struct.pack_into("<I", header, 344, 11768 - 352)
        self.check_repair(stairs.TENEMENT, data, bytes(header) + near * 2 + atomics)

    def test_pump_only_changes_tread_material_and_enclosing_lengths(self):
        prefix = bytearray(15234)
        for offset, end in ((0, 19154), (254, 19074), (282, 19074), (15190, 15766)):
            struct.pack_into("<I", prefix, offset + 4, end - offset - 12)
        steel = bytearray(b"S" * 152)
        for offset, size in ((4, 140), (56, 76), (84, 20)):
            struct.pack_into("<I", steel, offset, size)
        tail = bytes(steel) + b"G" * (19154 - 15450)
        data = bytes(prefix) + b"B" * 64 + tail
        for offset, end in ((0, 19238), (254, 19158), (282, 19158), (15190, 15850)):
            struct.pack_into("<I", prefix, offset + 4, end - offset - 12)
        for offset, size in ((4, 136), (56, 72), (84, 16)):
            struct.pack_into("<I", steel, offset, size)
        treads = bytes(steel[:92]) + b"metal_stair_64H\0" + bytes(steel[112:])
        self.check_repair(stairs.PUMP, data, bytes(prefix) + treads + tail)
