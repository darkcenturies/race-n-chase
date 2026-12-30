"""Use the player's masked fire escapes in the Portland and Staunton courtyards."""
from xml.etree import ElementTree as ET

from .callahan import CITY
from .chinatown import IMAGE, SOURCES
from .recipes import digest


# The four replacements have the same triangles and UVs as Classic but
# collapse the ladder, rail and platform masks to a single opaque material.
INPUTS = {
    CITY + "firescapa1.dff": "4c69a857ecd347adf97acba2f5cbed029b9cd499b908fac77ba6c9c65956c4bf",
    CITY + "firescapb1.dff": "c9ee2e539a3b823ea9abfc1d28a6d95a33b1f0808705d3c384015e137d0218f0",
    CITY + "block3_fireesc_1.dff": "500d4e9e2b521a222a775d2babcefefdce741fdf96c6a354dcf3d7e5fded43d6",
    CITY + "block3_fireesc_2.dff": "c6987abd126beb72258bf98802f98bde932298e2c187c6f5addee63f9857ff34",
}

# Classic PC IMG offsets and clump lengths, without sector padding.
ORIGINALS = {
    "firescapa1.dff": (168202240, 8285, "d55b72a636c2e1a6363d8f42c77683dafb202a393769fdc92bc494b8bb94f176"),
    "firescapb1.dff": (153694208, 5113, "2a3a87a82b7b46812c7f283d289982a4c7d769e42e9391a6bca900594923c546"),
    "block3_fireesc_1.dff": (138393600, 18756, "36a5abe689e92874813c59147c06f241607df996b5e186507fe0a59669a1faca"),
    "block3_fireesc_2.dff": (138414080, 56884, "cc47e262fcefdfa58aa21b0ea823fff94d660ae0669f6893e050b0e81882d781"),
}
VARIANT = "modloader/GTA III Beta/Portland Final/City/variants/GTA III Beta/"


def omit(name, data):
    if name not in INPUTS:
        return False
    if digest(data) != INPUTS[name]:
        raise ValueError("Unexpected fire escape replacement " + name)
    return True


def add_classic_recipes(xml, source=None):
    """Both Beta modes load variants last, overriding old links in a warm cache."""
    if source is None:
        hashes = [n.get("sha") for n in xml.findall("source") if n.get("path") == IMAGE]
        if hashes != [SOURCES[IMAGE]]:
            raise ValueError("Unexpected Classic PC source " + IMAGE)
    else:
        image = source(IMAGE)
        for name, (start, size, expected) in ORIGINALS.items():
            if digest(image[start:start + size]) != expected:
                raise ValueError("Unexpected Classic fire escape " + name)
    paths = {n.get("path", "").casefold() for n in xml.findall("file")}
    if any((VARIANT + name).casefold() in paths for name in ORIGINALS):
        raise ValueError("Duplicate fire escape recipe")
    for name, (start, size, expected) in ORIGINALS.items():
        row = ET.SubElement(xml, "file", path=VARIANT + name, size=str(size), sha=expected)
        ET.SubElement(row, "copy", source=IMAGE, start=str(start), size=str(size))
