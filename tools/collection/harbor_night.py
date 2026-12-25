"""Stage GTA III Harbor Nights Forever components from a local classic PC import."""

import argparse
from hashlib import sha256
from pathlib import Path
import re
from tempfile import TemporaryDirectory

INPUTS = {
    "timecyc.dat": "1dfcf54f387ff31347ba996f4b91a912f83f2377c0bb969a55a4d7857637891e",
    "particle.cfg": "e9dbaf53033287cdaa6322ddf093bf67d9c40056c7062742af4b11572dc91153",
}
# Ambient, upper sky and horizon in clear, cloudy, rainy and foggy weather.
NIGHT = (
    (37, 46, 58, 4, 7, 16, 15, 23, 36),
    (38, 46, 52, 13, 20, 29, 30, 40, 49),
    (27, 46, 49, 7, 20, 26, 22, 46, 47),
    (49, 56, 61, 33, 41, 52, 57, 69, 76),
)
RAIN = {
    b"RAINDROP": (57, 72, 81),
    b"RAINDROP_SMALL": (18, 24, 28),
    b"RAIN_SPLASH": (36, 47, 53),
    b"RAIN_SPLASHUP": (48, 61, 68),
    b"WHEEL_WATER": (29, 38, 47),
    b"CAR_SPLASH": (50, 64, 76),
    b"EXHAUST_FUMES": (85, 99, 114),
}


def replace_fields(line, changes):
    fields = list(re.finditer(rb"\S+", line))
    for index in sorted(changes, reverse=True):
        a, b = fields[index].span()
        line = line[:a] + str(changes[index]).encode("ascii") + line[b:]
    return line


def atmosphere(data):
    lines = data.splitlines(keepends=True)
    rows = [i for i, line in enumerate(lines) if line.strip() and not line.lstrip().startswith(b"/")]
    if len(rows) != 96:
        raise ValueError("Expected four 24-hour weather tables")
    for row, i in enumerate(rows):
        weather, hour = divmod(row, 24)
        fields = lines[i].split()
        if len(fields) != 40:
            raise ValueError(f"Unexpected timecycle row {row}")
        # Keep sunrise and sunset colors. Fade toward a cooler night over three hours.
        weight = min(1, max(0, (abs(hour - 12) - 6) / 3))
        if not weight:
            continue
        changes = {}
        for column, target in zip((0, 1, 2, 6, 7, 8, 9, 10, 11), NIGHT[weather]):
            original = int(fields[column])
            changes[column] = round(original + 0.78 * weight * (target - original))
        lines[i] = replace_fields(lines[i], changes)
    return b"".join(lines)


def particles(data):
    lines = data.splitlines(keepends=True)
    pending = dict(RAIN)
    for i, line in enumerate(lines):
        name = line.split(maxsplit=1)[:1]
        if name and name[0] in RAIN:
            if name[0] not in pending:
                raise ValueError("Duplicate particle")
            lines[i] = replace_fields(line, dict(enumerate(pending.pop(name[0]), 1)))
    if pending:
        raise ValueError("Incomplete particle table")
    return b"".join(lines)


def stage(collection, destination):
    if destination.resolve().is_relative_to(collection.resolve()):
        raise ValueError("Stage outside the installed Collection")
    if destination.exists():
        raise FileExistsError(destination)
    source = collection / "shared/GTA III/data"
    payload = {}
    for filename, digest in INPUTS.items():
        data = (source / filename).read_bytes()
        if sha256(data).hexdigest() != digest:
            raise ValueError(f"Unrecognized classic PC input {filename}")
        payload[filename] = data
    with TemporaryDirectory(dir=destination.parent) as temp:
        root = Path(temp) / "pack"
        presets = Path(__file__).with_name("harbor_night")
        for label, key, filename, data in (
            ("Atmosphere", "atmosphere", "timecyc.dat", atmosphere(payload["timecyc.dat"])),
            ("Spray", "spray", "particle.cfg", particles(payload["particle.cfg"])),
            ("Color Filter", "grade", "colourfilter.dat", (presets / "colourfilter.dat").read_bytes()),
            ("PixelGFX Preset", "pixel", "pixelgfx.dat", (presets / "pixelgfx.dat").read_bytes()),
        ):
            name = "Harbor Night " + label
            folder = root / "modloader/GTA III Harbor Nights Forever" / name
            target = folder / "files/data" / filename
            target.parent.mkdir(parents=True)
            target.write_bytes(data)
            (folder / "mod.xml").write_text(
                f'<mod schema="1" id="harbor-night-{key}" name="{name}" '
                'engines="re3" category="Effects" layout="replacements" defaultEnabled="true" autoEnableDropIn="true" />\n',
                encoding="ascii",
            )
        root.rename(destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    parser.add_argument("destination", type=Path, help="New folder in an existing review directory")
    args = parser.parse_args()
    stage(args.collection, args.destination)
