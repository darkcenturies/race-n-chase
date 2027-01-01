"""Bind native contact response after motion and suspension on scratch copies."""
from pathlib import Path


def _replace(text, old, new, count=1):
    if text.count(old) != count:
        raise ValueError(f"Unexpected contact source, expected {count} occurrences of {old!r}")
    return text.replace(old, new)


def _classic(text, key):
    text = _replace(text, "(mB*speedB + mA*speedA)/(mA + mB)",
                    "RncContactSpeed(mB, speedB, mA, speedA)", 3)
    if key != "iii":
        text = _replace(text, "(2.0f*mA*speedA + mB*speedB)/(2.0f*mA + mB)",
                        "RncContactSpeed(2.0f*mA, speedA, mB, speedB)")
    for body in "AB":
        text = _replace(text,
            f"speedSum - (speed{body} - speedSum) * (A->m_fElasticity+B->m_fElasticity)/2.0f",
            f"RncContactRebound(speedSum, speed{body}, A->m_fElasticity+B->m_fElasticity, RNC_CONTACT_SUM)",
            3 if key == "iii" and body == "B" else 4)

    # Preserve the build's FIX_BUGS choice for the double-clamp case.
    text = _replace(text, "\tfloat impulseLimit;\n\tCPhysical *A = this;",
                    "\tCPhysical *A = this;")
    second = "if(impulseB > impulseLimit) impulseB = impulseLimit;"
    for a in ("A->m_fMass", "massA"):
        for b in ("B->m_fMass", "massB"):
            text = _replace(text, f"({b}*fOtherSpeedB + {a}*fOtherSpeedA)/({b} + {a})",
                            f"RncContactSpeed({b}, fOtherSpeedB, {a}, fOtherSpeedA)")
            old = f"""impulseA = (speedSum - fOtherSpeedA) * {a};
			impulseB = (speedSum - fOtherSpeedB) * {b};
			impulseLimit = adhesiveLimit*CTimer::GetTimeStep();
			if(impulseA < -impulseLimit) impulseA = -impulseLimit;
"""
            prelude, clamp = "", "1"
            if a.startswith("A->") and b.startswith("B->"):
                old += f"""#ifdef FIX_BUGS
			{second}
#else
			if(impulseA < -impulseLimit) impulseA = -impulseLimit; // duplicate
#endif"""
                prelude = """#ifdef FIX_BUGS
			const int limitSecond = 1;
#else
			const int limitSecond = 0;
#endif
			"""
                clamp = "limitSecond"
            else:
                old += "\t\t\t" + second
            text = _replace(text, old, prelude + f"""RncContactFriction(speedSum, {a}, fOtherSpeedA, {b}, fOtherSpeedB,
				adhesiveLimit*CTimer::GetTimeStep(), {clamp}, &impulseA, &impulseB);""")
    return text


def _extended(text):
    text = _replace(text, "(Ma * Va + Mb * Vb) / (Ma + Mb)", "RncContactSpeed(Ma, Va, Mb, Vb)", 10)
    for factor in ("PED_PUSH_PED_MULT", "2.0f"):
        text = _replace(text, f"({factor} * Ma * Va + Mb * Vb) / ({factor} * Ma + Mb)",
                        f"RncContactSpeed({factor} * Ma, Va, Mb, Vb)")
    for speed in ("Va", "Vb"):
        text = _replace(text, f"Vcog - E * ({speed} - Vcog)",
                        f"RncContactRebound(Vcog, {speed}, E, RNC_CONTACT_MEAN)", 8)

    # The final contact path already supplies its per-contact limit.
    for scaled, second, count in ((True, False, 1), (True, True, 2), (False, True, 1)):
        old = """float fImpulseMagnitudeA = (Vcog - Va) * Ma;
            float fImpulseMagnitudeB = (Vcog - Vb) * Mb;

"""
        if scaled:
            old += "            fAdhesiveLimit *= CTimer::GetTimeStep();\n"
        first = """            if (fImpulseMagnitudeA < -fAdhesiveLimit)
                fImpulseMagnitudeA = -fAdhesiveLimit;"""
        old += first + "\n"
        if second:
            old += """
            if (fImpulseMagnitudeB > fAdhesiveLimit)
                fImpulseMagnitudeB = fAdhesiveLimit;"""
        else:
            old += "            // the original tests A twice here\n" + first
        limit = "fAdhesiveLimit * CTimer::GetTimeStep()" if scaled else "fAdhesiveLimit"
        text = _replace(text, old, f"""float fImpulseMagnitudeA, fImpulseMagnitudeB;
            RncContactFriction(Vcog, Ma, Va, Mb, Vb, {limit},
                               {int(second)}, &fImpulseMagnitudeA, &fImpulseMagnitudeB);""", count)
    return text


def _wheel(text, key):
    if key == "sa":
        text = _replace(text, "CMaths::Sqr(fStopSpeedAlongRight) + CMaths::Sqr(fStopSpeedAlongForward)",
                        "RncContactSlipSquared(fStopSpeedAlongRight, fStopSpeedAlongForward)", 2)
        return _replace(text, """float fMagnitude = fAdhesiveLimit / CMaths::Sqrt(fMagnitudeSqr) * fPercentageUsed;
        fStopSpeedAlongForward *= fMagnitude;
        fStopSpeedAlongRight *= fMagnitude;""",
            """RncContactTraction(&fStopSpeedAlongRight, &fStopSpeedAlongForward, fAdhesiveLimit,
                           fPercentageUsed, CMaths::Sqrt(fMagnitudeSqr), RNC_TRACTION_NORMALIZE_FIRST);""", 2)
    count = 1 if key == "iii" else 2
    text = _replace(text, "sq(right) + sq(fwd)", "RncContactSlipSquared(right, fwd)", count)
    return _replace(text, "right *= adhesion * tractionLoss / l;\n\t\tfwd *= adhesion * tractionLoss / l;",
                    "RncContactTraction(&right, &fwd, adhesion, tractionLoss, l, RNC_TRACTION_LOSS_FIRST);", count)


def patch(key: str, root: Path) -> None:
    if key not in {"iii", "vc", "openlcs", "sa"}:
        raise ValueError(f"Unsupported contact source: {key}")
    paths = ("Game/Core/Physical.cpp", "Game/Vehicles/Vehicle.cpp") if key == "sa" else (
        "entities/Physical.cpp", "vehicles/Vehicle.cpp")
    changes = {}
    for relative in paths:
        path = root / "src" / relative
        raw = path.read_bytes()
        text = raw.decode("latin1").replace("\r\n", "\n")
        if '#include "ContactCore.h"' in text:
            continue
        include = f'#include "{path.stem}.h"'
        text = _replace(text, include, include + '\n#include "ContactCore.h"')
        if path.stem == "Physical":
            text = _extended(text) if key == "sa" else _classic(text, key)
        else:
            text = _wheel(text, key)
        changes[path] = text.replace("\n", "\r\n" if b"\r\n" in raw else "\n").encode("latin1")
    for path, data in changes.items():
        path.write_bytes(data)
