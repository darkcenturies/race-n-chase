"""Synthetic PC slot structures for the read-only inspector. No game files."""
import contextlib
import io
import json
from pathlib import Path
import struct
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/story"))
import check_saves as saves


def u32(value):
    return struct.pack("<I", value)


def seal(body):
    return body + u32(sum(body) & 0xFFFFFFFF)


def sa_body():
    body = bytearray(202748)
    body[:5] = body[317:322] = b"BLOCK"
    body[5 + 0xC0] = 2
    body[322:326] = body[329:333] = u32(128)
    body[600:730] = b"BLOCK" * 26
    return body


def records(key):
    # Minimal reader fixtures, not playable saves.
    simple, budget, state, stride = {
        "iii": (192, 201728, 968, 136),
        "vc": (228, 201728, 584, 136),
        "lcs": (236, 262140, 1972, 544),
    }[key]
    first = bytearray(simple)
    first[64:68] = u32(262144 if key == "lcs" else 201729)
    if key == "lcs":
        first[-4:] = b"LCS7"
    data = u32(32) + bytes(32) + u32(state) + bytes(state)
    if key == "lcs":
        data += bytes(8)
    data += u32(1) + bytes(stride)
    chunks = [first + u32(8 + len(data)) + b"SCR\0" + u32(len(data)) + data]
    sizes = [0, 1566, 5484, 8, 4, 4, 1032, 9492, 2608, 292, 1544, 10100,
             152, 11548, 140, 12, 368, 424, 200, 744]
    tags = {9: b"RST", 10: b"RDR", 11: b"ZNS", 12: b"GNG", 13: b"CGN",
            15: b"AUD", 19: b"PTP"}
    if key == "vc":
        sizes.insert(3, 260)
        sizes[20:20] = [5380, 300]
        tags = {10: b"RST", 11: b"RDR", 12: b"ZNS", 13: b"GNG", 14: b"CGN",
                16: b"AUD", 22: b"PTP"}
    for index, size in enumerate(sizes[1:], 1):
        block = bytearray(u32(size) + bytes((size + 3) & ~3))
        if index == 1:
            block[4] = 1
        if index in tags:
            block[4:7] = tags[index]
            block[8:12] = u32(size - 8)
        chunks.append(block)
    padding = budget - sum(map(len, chunks))
    while padding > 0:
        n = min(padding, 55000)
        chunks.append(b"x" * n)
        padding -= n
    return chunks


def join(chunks):
    return b"".join(u32(len(c)) + c for c in chunks)


class StorySaveTests(unittest.TestCase):
    def test_native_shapes(self):
        for key in ("iii", "vc", "lcs"):
            with self.subTest(key=key):
                self.assertEqual(saves.verify(key, seal(join(records(key))))["threads"], 1)
        self.assertEqual(saves.verify("sa", seal(sa_body()))["script_globals_bytes"], 128)

    def test_pc_same_filename_different_format(self):
        for source, target in (("vc", "lcs"), ("lcs", "vc"), ("vc", "iii")):
            with self.assertRaises(ValueError):
                saves.verify(target, seal(join(records(source))))

    def test_lcs_rejects_non_native_script_stride(self):
        chunks = records("lcs")
        # Keep the budget and script size fields consistent while truncating
        # a thread to the legacy 32-bit size.
        del chunks[0][-8:]
        chunks[0][236:240] = u32(len(chunks[0]) - 240)
        chunks[0][244:248] = u32(len(chunks[0]) - 248)
        chunks[-1] += bytes(8)
        with self.assertRaisesRegex(ValueError, "thread"):
            saves.verify("lcs", seal(join(chunks)))

    def test_invalid_checksum_and_truncation(self):
        for key in saves.PREFIX:
            data = seal(sa_body() if key == "sa" else join(records(key)))
            with self.assertRaisesRegex(ValueError, "checksum"):
                saves.verify(key, data[:-4] + u32(1))
            for broken in (data[:-1], seal(data[:64]), seal(data[:-8])):
                with self.assertRaises(ValueError):
                    saves.verify(key, broken)

    def test_rechecksummed_records(self):
        for key, index, offset, value in (
            ("vc", 10, 4, b"XYZ\0"), ("vc", 1, 0, u32(0)),
            ("lcs", 0, 232, b"LCS6"), ("lcs", 0, 248, u32(0xFFFFFFFC)),
            ("iii", 0, 68, u32(4)), ("iii", 0, -120, u32(131072)),
            ("iii", 3, 4, u32(111)), ("iii", 14, 4, u32(501)),
        ):
            with self.subTest(key=key, index=index, offset=offset):
                chunks = records(key)
                chunks[index][offset:offset+4] = value
                with self.assertRaises(ValueError):
                    saves.verify(key, seal(join(chunks)))

    def test_sa_invalid_fields(self):
        for offset, value in [(317, 0), (5 + 0x86, 24), (5 + 0x8C, 60), (5 + 0xA8, 23),
                              (5 + 0xAC, 25), (5 + 0xCC, 8), (5 + 0xC0, 0), (329, 0)]:
            with self.subTest(offset=offset):
                body = sa_body()
                body[offset] = value
                with self.assertRaises(ValueError):
                    saves.verify("sa", seal(body))

    def test_install_scoped_missing_and_strict(self):
        def files(path):
            if path.parent.name == "sa":
                return [path / "gtasasf1.B", path / "GTASAsf2.b.bak", path / "GTAVCsf1.b"]
            return []

        for strict in (False, True):
            output = io.StringIO()
            args = ["--install", "test", "--json"] + (["--require-all"] if strict else [])
            with patch.object(Path, "is_dir", return_value=True), \
                 patch.object(Path, "exists", return_value=True), \
                 patch.object(Path, "iterdir", files), \
                 patch.object(Path, "is_file", return_value=True), \
                 patch.object(Path, "is_symlink", return_value=False), \
                 patch.object(Path, "open", return_value=io.BytesIO(seal(sa_body()))) as opened, \
                 contextlib.redirect_stdout(output):
                self.assertEqual(saves.main(args), int(strict))
                opened.assert_called_once_with("rb")
            result = json.loads(output.getvalue())
            self.assertEqual(result["missing"], ["iii", "vc", "lcs"])
            self.assertEqual(len(result["slots"]), 1)


if __name__ == "__main__":
    unittest.main()
