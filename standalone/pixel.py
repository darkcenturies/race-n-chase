"""Stage the pinned, opt-in PixelGFX module for Classic."""
from xml.etree import ElementTree as ET

from verify import digest, require

PIXEL = "157ca87feff99446a0acad47a6ebdee6f3eee59344f009ecbae4be8f63ffa8b1"
SETTINGS = "4ae0c259a2f02f32bf6b6cd885087e08f15b0dca317e9d9a2e24f37e895934dc"


def add(root, manifest, collection, pixel_module=None):
    def put(relative, data):
        src = "modloader/.data/pixel/" + relative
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
