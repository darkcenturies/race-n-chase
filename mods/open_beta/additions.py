"""Curated Open Beta additions. Read only the pinned model and texture inputs."""
import json
from pathlib import Path
from xml.etree import ElementTree as ET

from tools.open_beta.verify import require
from .recipes import digest

SOURCE = Path(__file__).parent
LOCK = json.loads((SOURCE / "additions.json").read_bytes())
EXTRA = LOCK["mods"]


def files(collection):
    result = {}
    for label, item in EXTRA.items():
        path = item["path"]
        if item["id"].startswith("loose-vehicle-"):
            continue
        xml = (SOURCE / "modloader" / label / "mod.xml").read_bytes()
        manifest = ET.fromstring(xml)
        require(manifest.get("id") == item["id"] and manifest.get("name") == label,
                "Unexpected mod registration " + label)
        result[path + "/mod.xml"] = xml
    for name, expected in LOCK["assets"].items():
        require(any(name.startswith(m["path"] + "/") for m in EXTRA.values()) and
                Path(name).suffix.lower() in {".dff", ".txd"} and ".." not in name,
                "Unexpected asset " + name)
        data = (collection / name).read_bytes()
        require(digest(data) == expected, "Changed mod asset " + name)
        result[name] = data
    return result


def preset(original):
    lines = original.decode("utf-8-sig").splitlines()
    def insert(section, values):
        index = lines.index("[Profiles.Beta." + section + "]") + 1
        lines[index:index] = values
    insert("IncludeMods", [item["id"] for item in EXTRA.values()])
    insert("KnownFolders", [item["id"] for item in EXTRA.values() if item["id"].startswith("loose-")])
    insert("Priority", ["beta-canopy-shadows=100", EXTRA["Cartel Summer D"]["id"] + "=100",
                        EXTRA["Petrol Advertising"]["id"] + "=100"])
    return ("\r\n".join(lines) + "\r\n").encode("utf-8")
