"""Resolve frequently updated static shadows without caching missing receivers."""
import re


def patch(key, root):
    hosted = key == "sa"
    path = root / "src" / ("Game/Renderer" if hosted else "renderer") / "Shadows.cpp"
    text = path.read_text(encoding="latin1")
    if hosted:
        anchor = (r"ShadowNum = 0;\s+while \(ShadowNum < MAX_STATIC_SHADOWS &&\s+"
                  r"\(ID != aStaticShadows\[ShadowNum\]\.ID \|\| aStaticShadows\[ShadowNum\]\.pFirstBunch == NULL\)\)"
                  r"\s+\{\s+ShadowNum\+\+;\s+\}")
        lookup = """ShadowNum = (Int16)rncSlots.find(aStaticShadows, MAX_STATIC_SHADOWS, ID,
            &CStaticShadow::ID, &CStaticShadow::pFirstBunch);"""
    else:
        anchor = (r"nSlot = 0;\s+while \( nSlot < MAX_STATICSHADOWS && !\(nID == aStaticShadows\[nSlot\]\.m_nId"
                  r" && aStaticShadows\[nSlot\]\.m_pPolyBunch != (?:nil|NULL)\) \)\s+nSlot\+\+;")
        lookup = """nSlot = rncSlots.find(aStaticShadows, MAX_STATICSHADOWS, nID,
            &CStaticShadow::m_nId, &CStaticShadow::m_pPolyBunch);"""
    text, n = re.subn(anchor, "static rnc_shadow::Slots rncSlots;\n        " + lookup, text)
    if n != 1:
        raise ValueError(f"{path}: check static shadow lookup")
    path.write_bytes(('#include "ShadowSlots.h"\n' + text).encode("latin1"))
