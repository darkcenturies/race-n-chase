"""Synthetic script and archive fixtures. No campaign files or game required."""
from pathlib import Path
import struct
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/story"))
import check_campaigns as audit


def words(*values):
    return struct.pack(f"<{len(values)}I", *values)


VERSION = words(8, 42)


def archive():
    directory = b"VER2" + words(2)
    for sector, name in [(1, b"example.scm"), (2, b"version.scm")]:
        directory += struct.pack("<IHH24s", sector, 1, 0, name)
    return bytearray(directory.ljust(2048, b"\0") + b"ab".ljust(2048, b"\0") +
                     VERSION.ljust(2048, b"\0"))


def script(fmt, target=-7):
    stories = fmt == "lcs-pc"
    sa = fmt == "sa-pc"
    kind = 6 if stories else 1
    data = bytearray()

    def section(tag, body):
        data.extend(bytes([2, 0, kind]) + words(len(data)+8+len(body)) + bytes([tag]) + body)

    section(audit.LIMITS[fmt][0], bytes(8))
    saved = words(1) + struct.pack("<H", 8) if stories else b""
    section(0, saved + words(1) + bytes(24))
    mission = bytes([80, 0, kind]) + struct.pack("<i", target) + b"\x51\0"
    table = len(data)
    section(int(sa), words(0, len(mission), 2) + (words(3) if sa else b"") + bytes(8))
    offsets = len(data)-8
    if sa:
        streams = struct.pack("<20sII20sII", b"EXAMPLE", 500, 2, b"VERSION", 0, 8)
        section(2, words(8, 2) + streams)
        section(3, words(0))
        section(4, VERSION)
    data.extend(b"\x51\0")
    prefix = words(len(data), len(mission)) if stories else b""
    if not stories:
        data[table+8:table+12] = words(len(data))
    data[offsets:offsets+8] = words(len(data), len(data)+len(mission))
    return bytearray(prefix + data + mission + b"\x51\0")


class CampaignTests(unittest.TestCase):
    def test_formats_and_final_overlay(self):
        for fmt in audit.LIMITS:
            with self.subTest(fmt=fmt):
                data = script(fmt)
                result = audit.verify(fmt, data, archive())
                self.assertEqual((result["missions"], result["entry_calls"], result["last_bytes"]),
                                 (2, 1, 2))
                for broken in (data[:-1], data[:-2]+bytes(2)):
                    with self.assertRaisesRegex(ValueError, "mission 1"):
                        audit.verify(fmt, broken, archive())

    def test_dialect_and_gosub(self):
        with self.assertRaisesRegex(ValueError, "header"):
            audit.verify("iii-pc", script("vc-pc"))
        for target in (-8, 3, 90000):
            with self.assertRaisesRegex(ValueError, "GOSUB"):
                audit.verify("vc-pc", script("vc-pc", target))

    def test_native_tables(self):
        for fmt, offset, value, message in (
            ("lcs-pc", 4, 1, "prefix"), ("lcs-pc", 36, 16, "saved global"),
            ("iii-pc", 24, 201, "object table"), ("vc-pc", 64, 35001, "buffer"),
            ("sa-pc", 72, 1025, "locals"), ("iii-pc", 76, 1, "mission 0"),
        ):
            with self.subTest(fmt=fmt, message=message):
                data = script(fmt)
                data[offset:offset+4] = words(value)
                with self.assertRaisesRegex(ValueError, message):
                    audit.verify(fmt, data, archive())

    def test_version_marker_required(self):
        for offset, size in ((1, 8), (0, 7)):
            data = script("sa-pc")
            pos = data.index(b"VERSION") + 20
            data[pos:pos+8] = words(offset, size)
            with self.assertRaisesRegex(ValueError, "version"):
                audit.verify("sa-pc", data, archive())

    def test_stream_bindings(self):
        for offset, value, reason in ((4, 1, "count"), (8, 2, "overlap"), (40, 4, "extent"),
                                      (16, 0x41414141, "missing"), (2048, 0, "blank"), (4096, 9, "version")):
            with self.subTest(reason=reason):
                img = archive()
                img[offset:offset+4] = words(value)
                with self.assertRaisesRegex(ValueError, reason):
                    audit.verify("sa-pc", script("sa-pc"), img)

    def test_recovery_requires_matching_overlay_and_player(self):
        source = b"""WorldDoorBinding bindings[] = {
        { 64, 3, CVector(1.0f, 2.0f, 3.0f) } };
        GetModelInfo("model", &modelId) UsedObjectArray[1]
        playerCharBinding[] = { ARGUMENT_GLOBAL + 0, 0x02, ARGUMENT_GLOBAL + 0, 0x03 };"""
        player = b"\xfa\x01\xcc\x02\xcc\x03"
        door = b"\xa0\x02\x08\xff\xff\x04\x80\x3f\x09" + struct.pack("<f", 2)
        door += b"\x04\x40\x40\xcc\x03"
        data = bytearray(player.ljust(64, b"\0") + door.ljust(24, b"\0"))
        args = (Path(), data, (64, 88), 16, bytes(24)+b"MODEL\0")
        with patch.object(audit, "read", return_value=source):
            self.assertEqual(audit.check_recovery(*args), 2)
            for i in (0, 64, 70, 81):
                data[i] ^= 1
                with self.assertRaises(ValueError):
                    audit.check_recovery(*args)
                data[i] ^= 1


if __name__ == "__main__":
    unittest.main()
