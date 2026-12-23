"""Install the owner's three Luigi missions without importing the rest of the supplied SCM."""
import argparse
import struct
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory

from tools.collection import beta_luigi2
from tools.collection.beta_story_cars import BASE, STORY, LEFT_MODEL, WAGON_PAINT

SOURCE = "d84d4eb6df2f7c6678d7192a41603c598a9fc3c08d249da00de90aa01892b0b8"
SLOTS = (slice(208095, 212181), slice(212181, 218026), slice(222625, 237886))
SCRIPTS = {
    "Beta Story Cars": {
        "8de522ebb395c523d3fc431705433c623633bf2f8da7e21bf6ec04cd1ef46eef",
        "173f4813d78f6cad3c94737087e5911e4647f2eaebcf57d81f01c4d59fff6b52",
    },
    "Campus Story Heights": {
        "67f5deb587ed3d4792c17175c86abd76f4a196e3e4c0aedae149d3959fcda4e1",
        "ddb0d4d9f76b5a3c3d7d8ad903252025409ed2eb225d6c10531f987f8a530175",
    },
}

LANGUAGE = "d06abd91fe451a8c994809033ad0049bd01b9cf14a37e8fede86681ca282516a"
KEYS = ("LM2", "LM3", "FB_BACK", "FB_BUS", "FB_CLUB", "FB_LEAV",
        "FB_LOST", "FB_MOVE", "FB_ROOM", "FB_STOP")


def table(data):
    size, = struct.unpack_from("<I", data, 4)
    if data[:4] != b"TKEY" or data[8+size:12+size] != b"TDAT" or size % 12:
        raise ValueError("Expected III single-table text")
    length, = struct.unpack_from("<I", data, size+12)
    if size + length + 16 != len(data):
        raise ValueError("Invalid text length")
    entries = {name.rstrip(b"\0").decode("ascii"): offset
               for offset, name in struct.iter_unpack("<I8s", data[8:8+size])}
    if len(entries) * 12 != size:
        raise ValueError("Duplicate text entries")
    return entries, data[16+size:]


def merge_text(old, donor):
    """Preserve PS2 dialogue, frontend labels and all unrelated strings."""
    entries, original = table(old)
    selected, strings = table(donor)
    values = bytearray(original)
    for name in KEYS:
        start = end = selected[name]
        while end < len(strings) and strings[end:end+2] != b"\0\0":
            end += 2
        if end+2 > len(strings):
            raise ValueError(f"Unterminated {name}")
        value = strings[start:end+2]
        if name in entries and original.startswith(value, entries[name]):
            continue
        entries[name] = len(values)
        values.extend(value)
    if len(values) == len(original):
        return old
    keys = b"".join(struct.pack("<I8s", offset, key.encode("ascii"))
                    for key, offset in sorted(entries.items()))
    return (struct.pack("<4sI", b"TKEY", len(keys)) + keys
            + struct.pack("<4sI", b"TDAT", len(values)) + values)


def port(current, donor):
    if sha256(donor).hexdigest() != SOURCE or len(current) != len(donor):
        raise ValueError("Expected the supplied Luigi mission build")
    result = bytearray(current)
    for slot in SLOTS:
        result[slot] = donor[slot]
    # The donor already uses the Perennial, 79 degrees and the original
    # trigger bounds. Retain the owner's blue civilian and local pink palette.
    for at in LEFT_MODEL:
        if result[at:at+2] != bytes((4, 40)):
            raise ValueError("Unexpected second buyer")
        result[at+1] = 35
    if result[209589:209593] != bytes((4, 95, 4, 1)):
        raise ValueError("Unexpected Perennial paint")
    result[209590], result[209592] = WAGON_PAINT
    beta_luigi2.cutaway(result)
    return bytes(result)


def updates(root, donor, language):
    base = (root / "shared/GTA III/data/main.scm").read_bytes()
    if sha256(base).hexdigest() != BASE:
        raise ValueError("Expected the original III PC script")
    folder = root / "modloader" / STORY
    changes = {}
    if sha256(language).hexdigest() != LANGUAGE:
        raise ValueError("Expected the matching american.gxt")
    for lang in ("american", "english"):
        path = folder / f"PS2 Cutscene Dialogue/files/TEXT/{lang}.gxt"
        old = path.read_bytes()
        new = merge_text(old, language)
        if old != new:
            changes[path] = (old, new)
    for name, known in SCRIPTS.items():
        path = folder / name / "files/data/main.scm"
        current = path.read_bytes()
        updated = port(current, donor)
        if current == updated:
            continue
        if sha256(current).hexdigest() not in known:
            raise ValueError(f"Custom Story mission content at {path}")
        changes[path] = (current, updated)
    if any(p.resolve() != p for p in changes):
        raise ValueError("Expected local Story files")
    return changes


def install(root, donor, language):
    for path, (old, new) in updates(root.resolve(), donor, language).items():
        with TemporaryDirectory(dir=path.parent) as temp:
            stage = Path(temp) / path.name
            stage.write_bytes(new)
            if path.read_bytes() != old:
                raise ValueError(f"Story changed during installation at {path}")
            stage.replace(path)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("language", type=Path)
    args = parser.parse_args()
    install(args.collection, args.source.read_bytes(), args.language.read_bytes())
