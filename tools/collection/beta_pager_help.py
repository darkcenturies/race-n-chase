"""A shared Beta Mod Loader switch for the native help channel."""
import argparse
from pathlib import Path
from tempfile import NamedTemporaryFile
from xml.etree import ElementTree as ET

ID = "beta-pager-help"
NAME = "Pager Help Messages"
SCOPE = "GTA III Beta"
SOURCE = Path(__file__).parent


def files():
    base = Path("modloader") / SCOPE / NAME
    manifest = ET.Element("mod", schema="1", id=ID, name=NAME, engines="re3",
                          category="HUD", defaultIn=SCOPE)
    return {base / "mod.xml": ET.tostring(manifest, encoding="utf-8"),
            base / "files/data/pagerhelp.dat": (SOURCE / "pagerhelp.dat").read_bytes()}


def install(root):
    """Add the component once, preserving custom text and subsequent opt-outs."""
    root = Path(root)
    assets = files()
    manifest = root / next(iter(assets))
    if manifest.exists():
        if ET.parse(manifest).getroot().get("id") != ID:
            raise ValueError(f"Unrelated mod at {manifest}")
        return
    ini = root / "profiles/Beta.ini"
    original = ini.read_bytes()
    marker = b"[Profiles.Beta.IncludeMods]"
    if original.count(marker) != 1:
        raise ValueError(f"Expected a single shared Beta selection in {ini}")
    newline = b"\r\n" if b"\r\n" in original else b"\n"
    if ID.encode() in original.splitlines():
        raise ValueError(f"Existing selection for {ID} in {ini}")
    for path, data in reversed(list(assets.items())):
        dest = root / path
        dest.parent.mkdir(parents=True, exist_ok=True)
        with dest.open("xb") as f:
            f.write(data)
    updated = original.replace(marker, marker + newline + ID.encode())
    with NamedTemporaryFile(dir=ini.parent, delete=False) as pending:
        pending.write(updated)
    try:
        if ini.read_bytes() != original:
            raise RuntimeError("The Beta selection changed during installation")
        Path(pending.name).replace(ini)
    finally:
        Path(pending.name).unlink(missing_ok=True)


def patch(source, edit):
    dest = source / "src/text"
    for name in ("BetaPagerHelp.inc", "BetaPagerHelp.h"):
        (dest / name).write_bytes((SOURCE / name).read_bytes())
    # Ask the controller manager for text instead of font-specific sprite tokens.
    signature = "GetWideStringOfCommandKeys(uint16 action, wchar *text, uint16 leight"
    edit("core/ControllerConfig.h", signature + ");", signature + ", bool plain = false);")
    controller = "core/ControllerConfig.cpp"
    edit(controller, signature + ")", signature + ", bool plain)")
    edit(controller, "Buttons = CFont::ButtonsSlot != -1 ?", "Buttons = !plain && CFont::ButtonsSlot != -1 ?", True)
    edit(controller, "if (CFont::PCKeySlot != -1)", "if (!plain && CFont::PCKeySlot != -1)")
    edit(controller, "if (++sets < nums)", "if (plain) return;\n\t\t\tif (++sets < nums)")
    # Some controller actions have no equivalent in the active gamepad layout.
    guard = "assert(Buttons[CPad::GetPad(0)->Mode][action] != nil);"
    edit(controller, guard, "if (plain && !Buttons[CPad::GetPad(0)->Mode][action]) return;\n\t\t" + guard)
    hud = "renderer/Hud.cpp"
    declaration = "void CHud::GetRidOfAllHudMessages()\n{"
    edit(hud, declaration, """namespace BetaPagerHelp { bool route(const wchar*, bool); void clear(); }

""" + declaration + "\n\tBetaPagerHelp::clear();")
    anchor = "#ifdef EX_PC_KEY_ICONS // Clear actions in the message"
    edit(hud, anchor, """        if (BetaPagerHelp::route(message, quick)) return;
""" + anchor)
    pager = "text/Pager.cpp"
    edit(pager, '#include "Camera.h"', '#include "Camera.h"\n#include "BetaPagerHelp.inc"')
    for method, call in (("ClearMessages", "BetaPagerHelp::clear();"),
                         ("Display", "if (BetaPagerHelp::display(m_messages[0].m_pText != nil)) return;")):
        anchor = f"CPager::{method}()\n{{"
        edit(pager, anchor, anchor + "\n\t" + call)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    install(parser.parse_args().collection)
