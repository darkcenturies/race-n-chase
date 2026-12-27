"""Stage Open Beta R3 from the verified R2 archive without rebuilding the player."""
import argparse
import gzip
import json
from pathlib import Path
from xml.etree import ElementTree as ET
from zipfile import ZipFile

from .build import check_mod_files, verify_tree
from .patch import INVENTORY, _validate
from .recipes import digest


R2 = "13340952a1ad4cab2343e38ef1cfd917b2b3c556bde095b06447402bd3667a4e"
RETIRED = "modloader/PixelGFX/"
SHARED = "modloader/shared/PixelGFX/"


def public_layout(data):
    layout = ET.fromstring(gzip.decompress(data))
    removed = []
    for row in list(layout):
        if (row.get("path", "").startswith((RETIRED, SHARED))
                or (row.tag == "mod" and row.get("name") == "PixelGFX")):
            removed.append(row.tag)
            layout.remove(row)
    output = ET.tostring(layout, encoding="utf-8")
    if sorted(removed) != ["file", "file", "metadata", "mod", "native"] or b"pixelgfx" in output.lower():
        raise ValueError("Unexpected R2 layout")
    return gzip.compress(output, mtime=0)


def stage(archive, root):
    with ZipFile(archive) as source:
        files, manifest = _validate(source)
        if manifest != R2:
            raise ValueError("Expected the original Open Beta R2 inventory")
        keep = {name: sha for name, sha in files.items() if not name.startswith(RETIRED)}
        check_mod_files(keep)
        replacements = {
            "engine/layout.gz": public_layout(source.read("engine/layout.gz")),
            "Read Me.txt": Path(__file__).with_name("Read Me.txt").read_text(encoding="utf-8").replace("\n", "\r\n").encode(),
        }
        root.mkdir()
        for name in keep:
            if name in replacements:
                data = replacements[name]
                (root / name).parent.mkdir(parents=True, exist_ok=True)
                (root / name).write_bytes(data)
                keep[name] = digest(data)
            else:
                source.extract(name, root)
    (root / INVENTORY).write_text(json.dumps(keep, indent=2, sort_keys=True),
                                  encoding="utf-8", newline="\n")
    verify_tree(root, keep["re3.exe"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("staging", type=Path)
    args = parser.parse_args()
    stage(args.archive, args.staging)
