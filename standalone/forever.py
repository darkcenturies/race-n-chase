"""Private GTA III Forever inputs from the reviewed Harbor Nights Collection build."""
from pathlib import Path
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET

from tools.collection.harbor_night import stage
from verify import digest, require

PIXEL = "c29cd74f9cb43fbe1cdf568a7b0d7c4cfc98377c8f4c4f6006c388f4665f56d6"
SETTINGS = "4ae0c259a2f02f32bf6b6cd885087e08f15b0dca317e9d9a2e24f37e895934dc"


def add(root, manifest, collection, pixel_module=None):
    """Keep the original four Harbor data overrides out of Classic and Beta."""
    def put(relative, data):
        src = "modloader/.data/forever/" + relative
        target = root / src
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        ET.SubElement(manifest, "file", path="modloader/" + relative, src=src, sha=digest(target))

    shared = collection / "modloader/shared/PixelGFX"
    for filename, expected in (("native/PixelGFX.val", PIXEL), ("PixelGFX.ini", SETTINGS)):
        source = pixel_module if filename == 'native/PixelGFX.val' and pixel_module else shared / filename
        require(digest(source) == expected, "Use the reviewed Collection PixelGFX input " + filename)
        put("shared/PixelGFX/" + filename, source.read_bytes())
    put("shared/PixelGFX/mod.xml",
        b'<mod schema="1" id="pixelgfx" name="PixelGFX" engines="re3" feature="pixelgfx" />\n')
    add_extra_lights(put)
    with TemporaryDirectory(dir=root.parent) as temp:
        pack = Path(temp) / "pack"
        stage(collection, pack)
        harbor = pack / "modloader/GTA III Harbor Nights Forever"
        for file in sorted(harbor.rglob("*")):
            if file.is_file():
                put("GTA III Forever/" + file.relative_to(harbor).as_posix(), file.read_bytes())


def add_extra_lights(put):
    put("GTA III Forever/Extra Lights/mod.xml",
        b'<mod schema="1" id="extra-lights" name="Extra Lights" engines="re3" '
        b'category="Effects" layout="replacements" defaultEnabled="true" />\n')
    put("GTA III Forever/Extra Lights/files/data/extra-lights.dat",
        Path(__file__).with_name("extra-lights.dat").read_bytes())


def add_interface(root, manifest, binaries):
    """Package the two optional native replacements only for GTA III Forever."""
    for part, label in (("hud", "HUD"), ("menu", "Menus")):
        key = "harbor-" + part
        row = ET.Element("mod", schema="1", id=key, name="Harbor Night " + label,
                         engines="re3", category="Interface", feature=key, defaultEnabled="false")
        for path, data in (("mod.xml", ET.tostring(row, encoding="utf-8")),
                           ("native/" + key + ".val", (binaries / (key + ".val")).read_bytes())):
            relative = "GTA III Forever/Harbor Night " + label + "/" + path
            src = "modloader/.data/forever/" + relative
            target = root / src
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
            ET.SubElement(manifest, "file", path="modloader/" + relative, src=src, sha=digest(target))
