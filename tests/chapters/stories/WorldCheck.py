"""One generated sector, with inline and referenced matrices."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib


def verify(valid):
    lvz.write_bytes(zlib.compress(level))
    lvz.with_suffix(".IMG").write_bytes(bytes(2048) + block)
    test = subprocess.run([sys.argv[1], str(lvz)], text=True, capture_output=True)
    assert test.returncode == (0 if valid else 1), test.stderr
    if valid:
        assert test.stdout.splitlines() == ["42 3 2 1 -3 4 5", "1 2"]


with tempfile.TemporaryDirectory() as tmp:
    lvz = Path(tmp) / "SAMPLE.LVZ"
    level = bytearray(0x420)
    block = bytearray(0x160)
    struct.pack_into("<4sIII", level, 0, b"DLRW", 0, len(level), len(level))
    for row in range(37):
        struct.pack_into("<II", level, 36 + row * 8, 0x420 if row else 0x400, 5)
    struct.pack_into("<I", level, 32 + 0x12c, 5)
    struct.pack_into("<4s6I", level, 0x400, b"DLRW", 0, len(block), len(block), len(block), 0, 2048)
    struct.pack_into("<9I", block, 8, *([0x60] * 3 + [0x100] * 6))
    struct.pack_into("<HH", block, 0x40, 0x802a, 3)
    struct.pack_into("<fff", block, 0x80, -3, 4, 5)
    struct.pack_into("<I", block, 0x9c, 0x70)
    verify(True)
    struct.pack_into("<I", block, 0x9c, 0xfffffffc)
    verify(False)
    struct.pack_into("<I", block, 0x9c, 0)
    struct.pack_into("<I", block, 8, 0x61)
    verify(False)
    struct.pack_into("<I", block, 8, 0x60)
    block.pop()
    verify(False)
    block.append(0)
    struct.pack_into("<I", level, 36, 0xfffffffc)
    verify(False)
