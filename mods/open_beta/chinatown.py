"""Restore the Classic Chinatown corner in a clean, extracted 1.0 staging tree."""
import argparse
import gzip
import json
from pathlib import Path
import struct
from xml.etree import ElementTree as ET

from .recipes import digest

PUBLIC_INVENTORY = "edefabcd9ac10439c3060c6751dafb8838b2c3b45951a73241b2e2fe1dbd217d"
TRAINER = "modloader/Trainer/trainer-re3.dll"
R2_TRAINER = "4ee99ef9dadcba7e4d54ab519b672a8a47614574c6cc1120a587f7c7ba9326c6"
CITY = "modloader/City & Roads/"
COL = "/collision-overlays/data/maps/industsw/industsw.col"
CORNER = CITY + "Chinatown Brick Corner"
STREETS = CITY + "Portland/Streets" + COL
MODELS = {"chinabuilds07", "lodnabuilds07"}
MESHES = {folder + "/" + model + ".dff"
          for folder in (CORNER, CITY + "Portland/City") for model in MODELS}
MESHES.add(CITY + "Mixed Lighting/chinabuilds07.dff")

# Validated offsets in the supported Classic PC install. DFFs stop at the
# RenderWare clump boundary, excluding the remainder of the IMG sector.
IMAGE = "models/gta3.img"
COLLISION = "data/maps/industsw/industsw.col"
SOURCES = {
    IMAGE: "d0195989d780a021698523da296822d59cbb8b3ea45c639c3e8f5334de6eec25",
    COLLISION: "5be9189682b49de6db4b489ba7871d5ef96d209d4675b6c3cf4e82eb448a6d87",
}
ORIGINALS = {
    "chinabuilds07.dff": (IMAGE, 152897536, 63017, "c22fac83b4f7026c0c3e1a12b8f957dc47e2574cf0ef14f66451acde9970b9cd"),
    "lodnabuilds07.dff": (IMAGE, 154687488, 4044, "d1d68fe150b98d7631b0a33df9f27e076e590fe87c68a2d66ddd220c2eaca0e5"),
    # Adjacent full-detail and LOD collision records.
    COL.lstrip("/"): (COLLISION, 101616, 936, "70d3d43567f3296ff294a75a404925d38ee14d6297b4e027babbfc83375432d2"),
}


def add_classic_recipes(recipes, read_source=None):
    """Shadow 1.0 hard links in the shared cache without touching a user's files.

    ReadReplacements applies variants after files. Use the same names at each
    old provider, independent of user-defined priorities and previous launches.
    """
    if read_source is None:
        # A previously published tree already has its original source list.
        sources = {n.get("path"): n.get("sha") for n in recipes.findall("source")}
        if COLLISION not in sources:
            ET.SubElement(recipes, "source", path=COLLISION, sha=SOURCES[COLLISION])
            sources[COLLISION] = SOURCES[COLLISION]
    else:
        # During a fresh build Recipes.write emits the source list itself.
        sources = {name: digest(read_source(name)) for name in SOURCES}
    for name, sha in SOURCES.items():
        if sources.get(name) != sha:
            raise ValueError("Unexpected Classic PC source " + name)
    existing = {n.get("path") for n in recipes.findall("file")}
    for folder, names in (
        ("Chinatown Brick Corner", ORIGINALS),
        ("Portland Final/City", ("chinabuilds07.dff", "lodnabuilds07.dff")),
        ("Mixed Lighting", ("chinabuilds07.dff",)),
    ):
        for name in names:
            path = f"modloader/GTA III Beta/{folder}/variants/GTA III Beta/{name}"
            if path in existing:
                raise ValueError("Duplicate Classic recipe " + path)
            source, start, size, sha = ORIGINALS[name]
            row = ET.SubElement(recipes, "file", path=path, sha=sha, size=str(size))
            ET.SubElement(row, "copy", source=source, start=str(start), size=str(size))


def strip_collision(data, expected):
    """Leave every unrelated COLL record intact, including its original padding."""
    output = bytearray()
    found = set()
    offset = 0
    while offset < len(data):
        if len(data) - offset < 8 or data[offset:offset+4] != b"COLL":
            raise ValueError("Invalid Chinatown collision header")
        size = struct.unpack_from("<I", data, offset + 4)[0]
        end = offset + 8 + size
        if size < 64 or end > len(data):
            raise ValueError("Invalid Chinatown collision length")
        name = data[offset+8:offset+30].split(b"\0")[0].decode("ascii").lower()
        if name in MODELS:
            if name in found:
                raise ValueError("Duplicate collision for " + name)
            found.add(name)
        else:
            output.extend(data[offset:end])
        offset = end
    if found != expected:
        raise ValueError("Unexpected Chinatown collision set")
    return bytes(output)


def restore(root, layout):
    # Both profiles use these same declarations. Leave the logical directories
    # and registration in place so saved selections and priorities still resolve.
    files = {row.get("src"): row for row in layout.findall("file")}
    overrides = {name for name in files if Path(name).stem.lower() in MODELS
                 and name.lower().endswith(".dff")}
    if overrides != MESHES:
        raise ValueError("Unexpected Chinatown mesh providers")
    changes = {name: b"" for name in MESHES}
    for path, names in ((STREETS, MODELS), (CORNER + COL, {"chinabuilds07"})):
        changes[path] = strip_collision((root / path).read_bytes(), names)
    if not changes[STREETS] or changes[CORNER + COL]:
        raise ValueError("Unexpected unrelated Chinatown collisions")
    for path in changes:
        if digest((root / path).read_bytes()) != files[path].get("sha"):
            raise ValueError("Modified staging input " + path)
    for path, data in changes.items():
        if data:
            (root / path).write_bytes(data)
            files[path].set("sha", digest(data))
        else:
            (root / path).unlink()
            layout.remove(files[path])
    return changes


def check_trainer(layout, hashes, data):
    rows = layout.findall(f"file[@src='{TRAINER}']")
    if len(rows) != 1 or rows[0].get("sha") != hashes[TRAINER]:
        raise ValueError("Unexpected Trainer layout")
    if digest(data) != R2_TRAINER:
        raise ValueError("Expected the verified R2 Trainer module")
    return rows[0]


def upgrade_staging(root, trainer=None):
    inventory = root / "engine/manifest.json"
    original = inventory.read_bytes()
    if digest(original) != PUBLIC_INVENTORY:
        raise ValueError("Expected the public Open Beta 1.0 inventory")
    hashes = json.loads(original)
    paths = {p.relative_to(root).as_posix() for p in root.rglob("*") if p.is_file()}
    if paths != set(hashes) | {"engine/manifest.json"}:
        raise ValueError("Use a fresh extraction of the public ZIP")
    for name, value in hashes.items():
        path = root / name
        if path.resolve() != root.resolve() / name or digest(path.read_bytes()) != value:
            raise ValueError("Unexpected staging input " + name)
    control = "engine/layout.gz"
    layout = ET.fromstring(gzip.decompress((root / control).read_bytes()))
    if trainer is not None:
        payload = trainer.read_bytes()
        row = check_trainer(layout, hashes, payload)
    recipes = ET.fromstring(gzip.decompress((root / "engine/recipes.gz").read_bytes()))
    add_classic_recipes(recipes)
    for name, data in restore(root, layout).items():
        if data:
            hashes[name] = digest(data)
        else:
            del hashes[name]
    if trainer is not None:
        (root / TRAINER).write_bytes(payload)
        row.set("sha", R2_TRAINER)
        hashes[TRAINER] = R2_TRAINER
    for name, tree in ((control, layout), ("engine/recipes.gz", recipes)):
        compressed = gzip.compress(ET.tostring(tree, encoding="utf-8"), mtime=0)
        (root / name).write_bytes(compressed)
        hashes[name] = digest(compressed)
    guide = Path(__file__).with_name("Read Me.txt").read_bytes()
    (root / "Read Me.txt").write_bytes(guide)
    hashes["Read Me.txt"] = digest(guide)
    inventory.write_text(json.dumps(hashes, indent=2, sort_keys=True), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("staging", type=Path)
    parser.add_argument("--trainer", type=Path, help="Verified Trainer DLL for the combined R2 release")
    args = parser.parse_args()
    upgrade_staging(args.staging, args.trainer)
