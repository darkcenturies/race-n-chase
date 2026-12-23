"""Install the shared Beta objective blips and bind the GTA 2000 flash cadence."""
import argparse
from pathlib import Path
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET

from .components import linked_hud_default

ID = "beta-blips"
NAME = "Blinking Blips"
SCOPE = "GTA III Beta"


def install(root):
    root = Path(root)
    folder = root / "modloader" / SCOPE / NAME
    ini = root / "profiles/Beta.ini"
    mod = ET.Element("mod", schema="1", id=ID, name=NAME, engines="re3",
                     componentOf="iii-beta-demo", defaultIn=SCOPE, defaultEnabled="true")
    if folder.exists():
        if ET.parse(folder / "mod.xml").getroot().attrib != mod.attrib:
            raise ValueError(f"Unrelated mod at {folder}")
        return  # A later opt-out is a saved choice.
    original = ini.read_bytes()
    updated = linked_hud_default(original, ID.encode())
    with TemporaryDirectory(dir=ini.parent) as tmp:
        pending = Path(tmp) / "Beta.ini"
        pending.write_bytes(updated)
        package = Path(tmp) / "package"
        package.mkdir()
        (package / "mod.xml").write_bytes(ET.tostring(mod, encoding="utf-8"))
        package.rename(folder)
        try:
            if ini.read_bytes() != original:
                raise RuntimeError("The Beta selection changed during installation")
            pending.replace(ini)
        except Exception:
            folder.rename(package)
            raise


def patch(engine):
    core = engine / "src/core"
    radar = core / "Radar.cpp"
    code = radar.read_text(encoding="latin1")
    # Only the two geometric draw functions are used for unsprited objectives.
    # Record the objective even on dark frames. Leave sprites and world markers alone.
    start = code.index("void CRadar::ShowRadarTrace(")
    stop = code.index("void CRadar::Shutdown()", start)
    body = code[start:stop]
    record = "Re3MapRecordObjective(x,y,red,green,blue);"
    outline = "if(!Re3HudAvailable())CSprite2d::"
    if body.count(record) != 2 or body.count(outline) != 4:
        raise ValueError("Unexpected GTA III radar trace geometry")
    body = body.replace(record, record + """
    const bool blink = CollectionFeatures::BetaBlips();
    if (blink && !gta2k::ObjectiveBlipOn(CTimer::GetTimeInMillisecondsPauseMode())) return;""")
    body = body.replace(outline, "if(!blink && !Re3HudAvailable())CSprite2d::")
    header = Path(__file__).resolve().parents[2] / "src/source/ObjectiveBlipFlash.h"
    (core / header.name).write_bytes(header.read_bytes())
    radar.write_bytes((code[:start] + '#include "ObjectiveBlipFlash.h"\n' + body + code[stop:]).encode("latin1"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    install(parser.parse_args().collection)
