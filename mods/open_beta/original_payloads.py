"""Identify the source model behind each loose copy in original-files.xml."""
from xml.etree import ElementTree as ET

from .recipes import bind_members, digest


def annotate_models(data, source):
    """Keep the original spans for older players and add member-relative offsets."""
    manifest = ET.fromstring(data)
    if manifest.tag != "original-files" or manifest.get("schema") != "2":
        raise ValueError("Unrecognized original file list")
    parts = [part for part in manifest.findall("file/copy")
             if part.get("engine") == "re3" and part.get("source") == "models/gta3.img"]
    if not parts:
        return data
    image = source("models/gta3.img")
    bind_members(parts, source("models/gta3.dir"), len(image), size_attr="length")
    for part in parts:
        start, length = int(part.attrib["start"]), int(part.attrib["length"])
        if digest(image[start:start + length]) != part.get("sha256"):
            raise ValueError("Unexpected original model data for " + part.attrib["member"])
    return ET.tostring(manifest, encoding="utf-8", xml_declaration=True)
