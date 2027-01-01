"""Synthetic cases only. The reader runs with an isolated content root."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib


def read(name, valid=True):
    p = subprocess.run([sys.argv[1], name, str(root)], capture_output=True, text=True)
    if p.returncode != (0 if valid else 1):
        raise RuntimeError(f"{name}: unexpected reader result {p.returncode} {p.stderr}")
    return [list(map(int, row.split())) for row in p.stdout.splitlines()]


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    packed = root / "PS2/GAME.DTZ"
    packed.parent.mkdir()
    image = bytearray(0x2200)
    struct.pack_into("<4sIII", image, 0, b"GATG", 1, len(image), len(image))
    struct.pack_into("<I", image, 0xb4, 0x200)
    for c, base in enumerate((0x280, 0xdc0, 0x1000)):
        for i in range(3):
            image[0x200 + base + i * 192 + 191] = 3 * c + i + 1
    struct.pack_into("<h", image, 0x200 + 0x1b40 + 382, 1234)
    struct.pack_into("<h", image, 0x200 + 0x1cc0 + 382, -32)
    packed.write_bytes(zlib.compress(image))
    rows = read("vcs")
    assert len(rows) == 192 and rows[-1] == [23, 7, *range(1, 10), 1234, -32]
    packed.write_bytes(packed.read_bytes()[:-2])
    read("vcs", False)
    for bad in (0, 0x2200, 0xfffffffc):
        struct.pack_into("<I", image, 0xb4, bad)
        packed.write_bytes(zlib.compress(image))
        read("vcs", False)

    text = root / "data/timecyc.dat"
    text.parent.mkdir()
    for game, sky, slots, weathers in [
            ("iii", 6, 24, 4), ("vc", 15, 24, 7), ("openlcs", 15, 24, 8), ("sa", 9, 8, 23)]:
        lines = ["// header"]
        for w in range(weathers):
            for h in range(slots):
                values = [0] * 52
                values[:3] = [h, w, -1 if game == "openlcs" and h == 0 else h]
                values[sky:sky + 6] = range(7, 13)
                values[sky + 18:sky + 20] = [125.5, -12.5]
                lines.append(" ".join(map(str, values)))
        text.write_text("\n".join(lines))
        rows = read(game)
        assert len(rows) == slots * weathers
        assert rows[0][4] == (12 if game == "openlcs" else 0)
        assert rows[-1] == [22 if game == "sa" else 23, weathers - 1, slots - 1, weathers - 1,
                            slots - 1, *range(7, 13), 125, -12]
        text.write_text("\n".join(lines[:-1]))
        read(game, False)
