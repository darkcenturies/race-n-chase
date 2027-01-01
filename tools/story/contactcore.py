"""Bind native contact response after motion and suspension on scratch copies."""
from pathlib import Path
import re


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


def _response(text, key):
    if key == "sa":
        for body, sign, opposite in (("a", "", 0), ("b", "-", 1)):
            text = _replace(text, f"{sign}(V{body}2 - V{body}) * M{body};",
                            f"RncContactImpulse(V{body}2, V{body}, M{body}, {opposite});", 8)
        text = _replace(text, "            float fImpulseMagnitude = -fSpeedAlongSurface;\n\n", "")
        text = _replace(text, """fImpulseMagnitude *= MIN(1.0f, CTimer::GetTimeStepNonClipped() * PED_FRICTION_SHARE_PER_TIME_STEP);
            if (fImpulseMagnitude < -fAdhesiveLimit)
                fImpulseMagnitude = -fAdhesiveLimit;""",
            """float fImpulseMagnitude = RncContactSurface(fSpeedAlongSurface,
                MIN(1.0f, CTimer::GetTimeStepNonClipped() * PED_FRICTION_SHARE_PER_TIME_STEP), fAdhesiveLimit);""")
        return _replace(text, """float fImpulseMagnitude = -fSpeedAlongSurface * fMass;

            if (fImpulseMagnitude < -fAdhesiveLimit)
                fImpulseMagnitude = -fAdhesiveLimit;""",
                        "float fImpulseMagnitude = RncContactSurface(fSpeedAlongSurface, fMass, fAdhesiveLimit);")
    for body, sign, opposite in (("A", "", 0), ("B", "-", 1)):
        call = f"RncContactImpulse(e{body}, speed{body}, m{body}, {opposite});"
        text = _replace(text, f"{sign}(e{body} - speed{body}) * m{body};", call, 3)
        if key != "iii":
            text = _replace(text, f"{sign}(e{body}-speed{body}) * m{body};", call)
    if key == "iii":
        text = _replace(text, "(eA-speedA) * A->m_fMass * massFactorA;",
                        "RncContactImpulse(eA, speedA, A->m_fMass, 0) * massFactorA;")
    for weight, factor in (("", "1.0f"), (" * m_fMass", "m_fMass")):
        old = f"fImpulse = -fOtherSpeed{weight};\n\t\t\timpulseLimit = "
        start = text.index(old)
        line = text[start + len(old):].splitlines()[0]
        text = _replace(text, old + line + "\n\t\t\tif(fImpulse < -impulseLimit) fImpulse = -impulseLimit;",
                        f"impulseLimit = {line}\n\t\t\tfImpulse = RncContactSurface(fOtherSpeed, {factor}, impulseLimit);")
    return text


def _between(text, start, end):
    pos = text.index(start)
    return text[pos:text.index(end, pos + len(start))]


def _value(text, pattern):
    value, = re.findall(pattern, text)
    return value


def _classic_wheel(body, bike):
    start = "\t// how much force we want"
    end = "\tif(fwd != 0.0f || right != 0.0f)"
    old = _between(body, start, end)
    lateral = "float contactSpeedRight = DotProduct(wheelContactSpeed, wheelRight);"
    if bike:
        lateral = "float contactSpeedRight;\n" + _between(old, "\tif(special ==", "\t// moving sideways")
    kick = _between(old, "float fwdspeed =", "\n\t\t}").replace("right +=", "input.kick =")
    coast = _between(old, "\t\t\tif(m_fGasPedal", "\n\t\t}\n\n\t\tif(brake")
    spin = "WS_TRAC_FRAC_LIMIT" in old
    if spin:
        policy = _between(old, "float tractionLimit =", "\t\t\tif(bDriving && tractionLimit")
        policy += """    input.spinTest = RNC_SPIN_FORCE;
    input.spinThreshold = tractionLimit;
    input.spinLoss = (GetStatus() == STATUS_PLAYER || GetStatus() == STATUS_PLAYER_REMOTE)
        ? 1.0f - Abs(m_fGasPedal) * WS_ALREADY_SPINNING_LOSS : 1.0f;
    input.repeatSpinLoss = 1;"""
    else:
        threshold = _value(old, r"bDriving && contactSpeedFwd < ([\d.]+f)")
        policy = f"input.spinThreshold = {threshold};\n    input.spinLoss = 1.0f;"
    lock = _value(old, r"Abs\(contactSpeedFwd\) > ([\d.]+f)")
    binding = f"""    const float contactSpeedFwd = DotProduct(wheelContactSpeed, wheelFwd);
    {lateral}
    RncWheelInput input = {{}};
    input.speed = contactSpeedFwd;
    input.sideSpeed = contactSpeedRight;
    input.thrust = thrust;
    input.brake = brake;
    input.contacts = wheelsOnGround;
    input.adhesion = adhesion;
    input.step = CTimer::GetTimeStep();
    input.tractionLoss = pHandling->fTractionLoss;
    input.forwardShare = input.sideShare = 1.0f;
    input.sideGrip = {"destabTraction" if bike else "1.0f"};
    input.lockSpeed = {lock};
    input.spinning = *wheelState == WHEEL_STATE_SPINNING;
    const bool slipping = *wheelState != WHEEL_STATE_NORMAL;
    bAlreadySkidding = bAlreadySkidding || slipping;
    input.alreadySkidding = bAlreadySkidding;
    input.reducedGrip = {"slipping" if spin else "bAlreadySkidding"};
    *wheelState = WHEEL_STATE_NORMAL;
    {policy}
    if (contactSpeedRight != 0.0f && wheelStatus == WHEEL_STATUS_BURST) {{
        input.damaged = 1;
        {kick}
    }}
    RncWheelForces forces;
    if (RncContactWheel(&input, &forces)) {{
{coast}
    }}
    RncResolveWheel(input, forces, brake, Sqrt);
    const tWheelState states[] = {{WHEEL_STATE_NORMAL, WHEEL_STATE_FIXED, WHEEL_STATE_SPINNING, WHEEL_STATE_SKIDDING}};
    *wheelState = states[forces.state];
    const float fwd = forces.forward, right = forces.lateral;
"""
    body = _replace(body, old, binding)
    return _wheel_output(body, bike, False)


def _extended_wheel(body, bike):
    old = _between(body, "    float fStopSpeedAlongForward = 0.0f,", "    if (fStopSpeedAlongForward != 0.0f ||")
    shares = _between(old, "    float fStopShareScale =", "    if (fSpeedAlongRight !=") if not bike else (
        _between(old, "    float fSpeedAlongRight;", "    if (fSpeedAlongRight !=") +
        "    float fSideShareScale = 1.0f;\n    if (fSpeedAlongRight != 0.0f) {\n" +
        _between(old, "        float fSideShareScale = WallGrip", "        fStopSpeedAlongRight =").replace(
            "float fSideShareScale", "fSideShareScale") + "    }\n")
    kick = _between(old, "MIN(fSpeedAlongForward,", " * fSideShareScale;")
    coast = _between(old, "        if (!bBraking &&", "\n\n        if (fDriveDeceleration <=")
    coast = coast.replace("!bBraking && ", "").replace("fStopSpeedAlongForward", "forces.forward")
    lock = _value(old, r"CMaths::Abs\(fSpeedAlongForward\) > ([\d.]+f)")
    if bike:
        threshold = _value(old, r"bDriving && fSpeedAlongForward < ([\d.]+f)")
        policy = f"input.spinThreshold = {threshold};\n    input.spinLoss = 1.0f;"
    else:
        policy = _between(old, "float fSpinupLimit =", "            if (bDriving && CMaths")
        policy += """    input.spinTest = RNC_SPIN_FORCE;
    input.spinThreshold = fSpinupLimit;
    input.spinLoss = (GetStatus() == STATUS_PLAYER || GetStatus() == STATUS_PLAYER_REMOTE)
        ? 1.0f - CMaths::Abs(m_fGasPedal) * WS_ALREADY_SPINNING_LOSS : 1.0f;"""
    binding = f"""    const float fSpeedAlongForward = DotProduct(vecSpeed, vecForward);
    RncWheelInput input = {{}};
    input.spinning = *pWheelState == WS_SPINNING;
    const bool slipping = *pWheelState != WS_ROLLING;
    bAlreadySkidding = bAlreadySkidding || slipping;
    input.alreadySkidding = bAlreadySkidding;
    input.reducedGrip = {"bAlreadySkidding" if bike else "slipping"};
    *pWheelState = WS_ROLLING;
{shares}
    input.speed = fSpeedAlongForward;
    input.sideSpeed = fSpeedAlongRight;
    input.thrust = fDriveAcceleration;
    input.brake = fDriveDeceleration;
    input.contacts = nNoOfContactWheels;
    input.adhesion = fAdhesiveLimit;
    input.step = CTimer::GetTimeStep();
    input.tractionLoss = pHandling->fTractionLoss;
    input.forwardShare = {"1.0f" if bike else "fStopShareScale"};
    input.sideShare = fSideShareScale;
    input.sideGrip = {"fSideAdhesiveMult" if bike else "1.0f"};
    input.lockSpeed = {lock};
    input.order = RNC_TRACTION_NORMALIZE_FIRST;
    {policy}
    if (fSpeedAlongRight != 0.0f && nWheelDamage == 1) {{
        input.damaged = 1;
        input.kick = {kick};
    }}
    RncWheelForces forces;
    if (RncContactWheel(&input, &forces)) {{
{coast}
    }}
    RncResolveWheel(input, forces, fDriveDeceleration, CMaths::Sqrt);
    const tWheelState states[] = {{WS_ROLLING, WS_LOCKED, WS_SPINNING, WS_SKIDDING}};
    *pWheelState = states[forces.state];
    const float fStopSpeedAlongForward = forces.forward, fStopSpeedAlongRight = forces.lateral;
"""
    return _wheel_output(_replace(body, old, binding), bike, True)


def _wheel_output(body, bike, extended):
    # Turn response uses the native normalisation and the actual lever arm.
    # Preserve the centre-of-mass offset where the port already applies it.
    for name in ("bBraking", "bDriving", "bReversing"):
        body = re.sub(rf"^[ \t]*static bool {name}(?: = false)?;\n", "", body, flags=re.M)
        body = body.replace(name, "forces." + name[1:].lower())
    if extended:
        start = "        CVector vecSpeed = vecRight * fStopSpeedAlongRight"
        old = _between(body, start, "        CVector vecNormalisedSpeed =")
        if bike:
            new = """        CVector vecSpeed, unusedTurn;
        RncWheelAxes(forces, vecForward, vecRight, 0.0f, 1.0f, input.order, vecSpeed, unusedTurn);
"""
        else:
            scale = _value(old, r"fSuspensionAntiDive \* ([\d.]+f)")
            new = f"""        CVector vecSpeed, vecRotSpeed;
        const bool bUseAltRotSpeed = RncWheelAxes(forces, vecForward, vecRight,
            pHandling->fSuspensionAntiDive, {scale}, input.order, vecSpeed, vecRotSpeed);
"""
    elif "CVector totalSpeed = fwd*wheelFwd" in body:
        old = _between(body, "\t\tCVector totalSpeed = fwd*wheelFwd", "\t\tCVector direction = totalSpeed;")
        scale = _value(old, r"([\d.]+f)\*pHandling->fSuspensionAntidiveMultiplier")
        new = f"""        CVector totalSpeed, turnDirection;
        const bool separateTurnForce = RncWheelAxes(forces, wheelFwd, wheelRight,
            pHandling->fSuspensionAntidiveMultiplier, {scale}, input.order, totalSpeed, turnDirection);
"""
    else:
        old = "\t\tCVector direction = fwd*wheelFwd + right*wheelRight;"
        new = """        CVector direction, unusedTurn;
        RncWheelAxes(forces, wheelFwd, wheelRight, 0.0f, 1.0f, input.order, direction, unusedTurn);"""
    body = _replace(body, old, new)
    if extended:
        old = _between(body, "        float fMass = m_fMass;", "        CVector vecForce =")
        arm = _value(old, r"(CrossProduct\(vecOffset, \w+\).MagnitudeSqr\(\))")
        turn = "fSpeedAlongNormal" if bike else "fRotSpeedAlongNormal"
        new = f"""        float fImpulseMagnitude, fImpulseMagnitudeRot;
        RncContactForces(fSpeedAlongNormal, {turn}, m_fMass, m_fTurnMass,
                         {arm}, &fImpulseMagnitude, &fImpulseMagnitudeRot);

"""
    else:
        old = _value(body, r"\t\tfloat impulse = speed\*m_fMass;\n\t\tfloat turnImpulse = .*?;")
        speed, args = re.search(r"turnImpulse = (\w+)\*GetMass\((.*)\);", old).groups()
        new = f"""        float impulse, turnImpulse;
        RncContactForces(speed, {speed}, m_fMass, m_fTurnMass,
                         CrossProduct({args}).MagnitudeSqr(), &impulse, &turnImpulse);"""
    return _replace(body, old, new)


def _wheel(text, key):
    bind = _extended_wheel if key == "sa" else _classic_wheel
    for bike in ([False] if key == "iii" else [False, True]):
        start = "CVehicle::ProcessBikeWheel(" if bike else "CVehicle::ProcessWheel("
        body = _between(text, start, "\n}")
        text = _replace(text, body, bind(body, bike))
    return text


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
            text = _response(text, key)
            text = _extended(text) if key == "sa" else _classic(text, key)
        else:
            text = _wheel(text, key)
        changes[path] = text.replace("\n", "\r\n" if b"\r\n" in raw else "\n").encode("latin1")
    for path, data in changes.items():
        path.write_bytes(data)
