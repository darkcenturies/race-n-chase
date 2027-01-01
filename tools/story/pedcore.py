"""Bind native pedestrian steering and proximity scans on disposable chapter copies."""
from pathlib import Path

_HEADER = '#include "PedCore.h"'


def _sort(text, sa):
    func = text.index("CPed::SortPeds(")
    start = text.index("\n{", func) + 2
    end = text.index("\n}", start)
    if text[start:end].count("SortPeds(") != 2 or text[start:end].count(".Magnitude()") != 3:
        raise ValueError("Unrecognized pedestrian distance ordering")
    body = """
    struct Nearby { CPed* origin; CPed** items; } nearby = {this, ITEMS};
    static const RncPedList ops = {
        [](void* state, int i) -> float {
            auto& scan = *static_cast<Nearby*>(state);
            return (scan.origin->GetPosition() - scan.items[i]->GetPosition()).Magnitude();
        },
        [](void* state, int i, int j) {
            CPed** items = static_cast<Nearby*>(state)->items;
            CPed* saved = items[i];
            items[i] = items[j];
            items[j] = saved;
        }
    };
    RncPedSort(&ops, &nearby, RANGE);"""
    return (text[:start] + body.replace("ITEMS", "apPeds" if sa else "list")
            .replace("RANGE", "nStartIndex, nEndIndex" if sa else "min, max") + text[end:])


def _classic(text):
    func = text.index("CPed::CalculateNewVelocity(")
    start = text.index("\t\tif (m_fRotationCur - PI > limitedRotDest)", func)
    end = text.index("\n\t\t}", text.index("limitedRotDest -= 2 * PI;", start)) + len("\n\t\t}")
    turn = text.index("\t\tfloat neededTurn = limitedRotDest - m_fRotationCur;", end)
    finish = text.index("\n\t}", turn)
    if "limitedRotDest -= 2 * PI;" not in text[start:end] or "m_fRotationCur -= headAmount;" not in text[turn:finish]:
        raise ValueError("Unrecognized pedestrian steering")
    # Keep any camera, attack and input adjustments to headAmount.
    return text[:start] + text[end:turn].strip("\n") + """
        const float delta = RncPedHeadingDelta(m_fRotationCur, limitedRotDest);
        RncPedSteer(&m_fRotationCur, delta, headAmount, 1.0f);""" + text[finish:]


def _accelerated(text):
    func = text.index("static bool StepPedHeading(")
    start = text.index("    if (fCurrentHeading + PI < fBestHeading)", func)
    end = text.index("    if (bIsPlayer)", start)
    turn = text.index("    if (fHeadingDiff > fMaxHeadingChange", end)
    finish = text.index("    return false;", turn)
    slow = text.index("    if (!bIsPlayer && CMaths::Abs(fHeadingDiff)", turn)
    condition = text[slow + len("    if ("):text.index(")\n", slow)]
    section = text[turn:finish]
    if section.count("PED_HEADING_RATE_ACCEL_ADD") != 2 or "fCurrentHeading += fHeadingDiff * 0.5f;" not in section:
        raise ValueError("Unrecognized accelerated steering")
    # Native acceleration, player policy and fixed-step scheduling remain local.
    def replace_once(old, new):
        nonlocal section
        if section.count(old) != 1:
            raise ValueError(f"Unrecognized steering statement: {old}")
        section = section.replace(old, new)

    replace_once("    if (fHeadingDiff > fMaxHeadingChange * CMaths::Abs(fAccel))",
                 f"""    const bool slowTurn = {condition};
    const int direction = RncPedSteer(&fCurrentHeading, fHeadingDiff,
        fMaxHeadingChange * CMaths::Abs(fAccel), slowTurn ? 0.5f : 1.0f);
    if (direction > 0)""")
    replace_once("    if (fHeadingDiff < -1.0f * (fMaxHeadingChange * CMaths::Abs(fAccel)))", "    if (direction < 0)")
    replace_once(f"    if ({condition})", "    if (slowTurn)")
    for step in ("+= fMaxHeadingChange * CMaths::Abs(fAccel)", "-= fMaxHeadingChange * CMaths::Abs(fAccel)",
                 "+= fHeadingDiff * 0.5f", "+= fHeadingDiff"):
        replace_once(f"        fCurrentHeading {step};\n", "")
    return (text[:start] + "    fHeadingDiff = RncPedHeadingDelta(fCurrentHeading, fBestHeading);\n\n"
            + text[end:turn] + section + text[finish:])


def _scanner(text):
    func = text.index("void CEntityScanner::ScanForEntitiesInRange(")
    start = text.index("                        for (int nTestDist", func)
    end = text.index("\n                    }", start)
    if "fDistSqr < fDistanceSqr[nTestDist]" not in text[start:end]:
        raise ValueError("Unrecognized proximity scan")
    return text[:start] + """                        const int slot = RncPedInsert(fDistanceSqr, iNoOfEntities, MAX_NUM_ENTITIES, fDistSqr);
                        if (slot >= 0)
                        {
                            for (int i = CMaths::Min(iNoOfEntities, MAX_NUM_ENTITIES - 1); i > slot; --i)
                                m_entities[i] = m_entities[i - 1];
                            m_entities[slot] = pEntity;
                            if (iNoOfEntities < MAX_NUM_ENTITIES)
                                ++iNoOfEntities;
                        }""" + text[end:]


def patch(key: str, root: Path) -> None:
    if key not in ("iii", "vc", "openlcs", "sa"):
        raise ValueError(key)
    sa = key == "sa"
    folder = root / "src" / ("Game/Peds" if sa else "peds")
    changes = {}
    files = ["Ped.cpp", "PedIntelligence.cpp"] if sa else ["Ped.cpp"]
    for name in files:
        path = folder / name
        raw = path.read_bytes()
        text = raw.decode("latin1").replace("\r\n", "\n")
        if _HEADER in text:
            continue
        if name == "Ped.cpp":
            text = _sort(text, sa)
            text = _accelerated(text) if sa else _classic(text)
        else:
            text = _scanner(text)
        start = text.index("#include")
        text = text[:start] + _HEADER + "\n" + text[start:]
        changes[path] = text.replace("\n", "\r\n" if b"\r\n" in raw else "\n").encode("latin1")
    for path, data in changes.items():
        path.write_bytes(data)
