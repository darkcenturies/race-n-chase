"""Bind suspension and transmission calculations after the Motion transform."""
from pathlib import Path
import re


def _once(text: str, old: str, new: str) -> str:
    if text.count(old) != 1:
        raise ValueError(f"Unexpected vehicle source: {old!r}")
    return text.replace(old, new)


def _between(text: str, begin: str, after: str) -> str:
    start = text.index(begin)
    return text[start:text.index(after, start + len(begin))]


def _captures(text: str, pattern: str, count: int = 1):
    matches = re.findall(pattern, text)
    if len(matches) != count:
        raise ValueError(f"Unexpected vehicle tuning: {pattern}")
    return matches[0]


def _suspension(text: str, key: str) -> str:
    if key == "sa":
        for order, product in (
            ("RNC_SPRING_COMPRESSION", "timeStep * (fCompression * m_fMass * fSpringStrength * {k}) * fSuspensionBias"),
            ("RNC_SPRING_NORMAL", "timeStep * m_fMass * fCompression * fSpringStrength * fSuspensionBias * {k}"),
        ):
            pattern = re.escape(product).replace(re.escape("{k}"), r"([\d.]+f)")
            scale = _captures(text, pattern)
            text = _once(text, product.format(k=scale),
                         f"RncVehicleSpring({order}, timeStep, fCompression, m_fMass, "
                         f"fSpringStrength, fSuspensionBias, {scale}, 1.0f)")
        old = _between(text, "    float fImpulseMagnitude = fDampeningScalar * timeStep;",
                       "    ApplyForce(fImpulseMagnitude * vecDirection, vecOffset, true);")
        mass = _between(old, "    CVector vecCOM", "    fImpulseMagnitude *= fMass;")
        heavy = _captures(old, r"fImpulseMagnitude \*= ([\d.]+f);")
        text = _once(text, old, mass + f"""\
    float fImpulseMagnitude = RncVehicleDampingLimited(fSpeedAlongDirection, trueSpeed,
        fDampeningScalar, timeStep, m_nPhysicalFlags.bExtraHeavy ? {heavy} : 1.0f,
        DAMPING_LIMIT_IN_FRAME, fMass, CMaths::Abs(fSpringForce) * DAMPING_LIMIT_OF_SPRING_FORCE);
""")
        old = _between(text, "    fSpeedAlongDirection = (fSpeedAlongDirection + trueSpeed)",
                       "    CVector vecForce = vecDirection * fImpulseMagnitude;")
        gain = _captures(old, r"fDampeningScalar \* -([\d.]+f);")
        heavy = _captures(old, r"fImpulseMagnitude \*= ([\d.]+f);")
        return _once(text, old, f"""\
    float timeStep = MIN(CTimer::GetTimeStep(), PHYSICAL_SPRING_MAX_TIMESTEP);
    float fImpulseMagnitude = RncVehicleDamping(fSpeedAlongDirection, trueSpeed,
        fDampeningScalar, timeStep, m_fMass, m_fTurnMass, vecOffset.MagnitudeSqr(),
        {gain}, m_nPhysicalFlags.bExtraHeavy ? {heavy} : 1.0f, 1);

""")

    # The alternative spring uses a positive impulse along the collision
    # normal. Keep direction flips and the heavy-body adjustment in the port.
    pattern = r"(-?GRAVITY)\*m_fMass\*step \* springConst \* compression \* bias\*([\d.]+f)"
    text, count = re.subn(pattern,
        r"RncVehicleSpring(RNC_SPRING_GRAVITY, step, compression, m_fMass, springConst, bias, \1, \2)", text)
    if count != {"iii": 1, "vc": 2, "openlcs": 3}[key]:
        raise ValueError("Unexpected suspension entry points")
    old = _between(text, "\tfloat impulse = -damping * (speedA + speedB)", "\tApplyMoveForce(springDir*impulse);")
    gain = _captures(old, r"\* step \* ([\d.]+f);")
    weight = "1.0f"
    if "bIsHeavy" in old:
        weight = "bIsHeavy ? " + _captures(old, r"impulse \*= ([\d.]+f);") + " : 1.0f"
    text = _once(text, old, f"""\
	float impulse = RncVehicleDamping(speedA, speedB, damping, step, m_fMass,
		m_fTurnMass, point.MagnitudeSqr(), {gain}, {weight}, 0);

""")
    if key == "openlcs":
        old = _between(text, "\tdamping *= step;", "\tApplyMoveForce(springDir*impulse);")
        heavy = _captures(old, r"damping \*= ([\d.]+f);")
        text = _once(text, old, f"""\
	CVector com = Multiply3x3(m_matrix, m_vecCentreOfMass);
	float impulse = RncVehicleDampingLimited(speedA, speedB, damping, step,
		bIsHeavy ? {heavy} : 1.0f, DAMPING_LIMIT_IN_FRAME, GetMass(point-com, springDir),
		Abs(dampingLimit)*DAMPING_LIMIT_OF_SPRING_FORCE);

""")
    return text


def _ratios(text: str, key: str) -> str:
    old = _between(text, "cTransmission::InitGearRatios(", "\n}")
    simple = _between(text, "cTransmission::CalculateGearForSimpleCar(", "\n}")
    if key == "sa":
        array, shift = "m_GearRatio", "fChange"
        count, top, reverse = "m_nNumberOfGears", "m_fMaxVelocity", "m_fMaxReverseVelocity"
        up, down = "CHANGE_UP_RATIO", "CHANGE_DOWN_RATIO"
        spacing = "RNC_RATIO_FRACTION"
        extra = _captures(old, r"FIRST_GEAR_EXTRA_VEL = ([\d.]+f);")
        velocity, speed, gear = "m_fVelocity", "CurrentVel", "nCurrentGear"
    else:
        array, shift = "Gears", "fShift"
        count, top, reverse = "nNumberOfGears", "fMaxVelocity", "fMaxReverseVelocity"
        up = _captures(old, r"fShiftUpVelocity = velocityDiff\*([\d.]+f)")
        down = _captures(old, r"fShiftDownVelocity = velocityDiff\*([\d.]+f)")
        spacing, extra = "RNC_RATIO_UNIFORM", "0.0f"
        if "baseVelocity" in old:
            spacing = "RNC_RATIO_STEP"
            extra = _captures(old, r"baseVelocity = ([\d.]+f)\*fMaxVelocity")
        velocity, speed, gear = "fCurVelocity", "speed", "gear"
    crossover = _captures(old, r"\[0\]\." + shift + r"UpVelocity = (-?[\d.]+f);")
    if f"[1].{shift}DownVelocity = {crossover};" not in old:
        raise ValueError("Unequal reverse and first crossover")
    table = f"""\
    const int slots = sizeof({array}) / sizeof({array}[0]);
    RncVehicleRatio values[slots];
    RncVehicleGearTable(values, slots, {count}, {top}, {reverse},
                        {crossover}, {up}, {down}, {spacing}, {extra});
    for (int i = 0; i < slots; ++i) {{
        {array}[i].fMaxVelocity = values[i].maximum;
        {array}[i].{shift}UpVelocity = values[i].up;
        {array}[i].{shift}DownVelocity = values[i].down;
    }}"""
    text = _once(text, old, old.split("{")[0] + "{\n" + table)
    # Some traffic gearboxes deliberately leave upshifts unclamped.
    ceiling = count if count in simple else "-1"
    body = f"""\
    {velocity} = {speed};
    const auto& ratio = {array}[{gear}];
    {gear} = (uint8)RncVehicleGear({speed}, {gear}, ratio.{shift}UpVelocity,
                                     ratio.{shift}DownVelocity, {ceiling});"""
    return _once(text, simple, simple.split("{")[0] + "{\n" + body)


def _transmission(text: str, key: str) -> str:
    text = _ratios(text, key)
    if key == "sa":
        old = _between(text, "    if (fVelocity > m_GearRatio[nCurrentGear]", "    float fMult, fScale;")
        text = _once(text, old, """\
    const auto& ratio = m_GearRatio[nCurrentGear];
    const int shift = RncVehicleShift(fVelocity, nCurrentGear, ratio.fChangeUpVelocity,
                                      ratio.fChangeDownVelocity, fThrottleSetting);
    if (shift) {
        nCurrentGear = (uint8)(nCurrentGear + shift);
        return CalculateDriveAcceleration(fThrottleSetting, nCurrentGear, fGearChangeCount, fVelocity,
                                          NULL, NULL, 0, 0);
    }

""")
        old = _between(text, "    fAcceleration = fCheat * m_fEngineAcceleration;", "    if (pEngineRevs && pEngineForce)")
        scale = _captures(old, r"fAcceleration \*= ([\d.]+f);")
        return _once(text, old, f"""\
    fAcceleration = RncVehicleDriveScaled(m_fEngineAcceleration, CTimer::GetTimeStep(),
        {scale}, fScale, fThrottleSetting, fCheat, fMult, 1);

""")
    for _ in range(2 if key == "openlcs" else 1):
        old = _between(text, "\tif(fVelocity > pGearRatio->fShiftUpVelocity){", "\n\t}\n\n") + "\n\t}"
        calls = re.findall(r"return CalculateDriveAcceleration\(.*?\);", old)
        if len(calls) != 2 or calls[0] != calls[1]:
            raise ValueError("Unexpected recursive drive calculation")
        reset = "\t\ttime = 0.0f;\n" if "time = 0.0f;" in old else ""
        text = _once(text, old, f"""\
	const int shift = RncVehicleShift(fVelocity, gear, pGearRatio->fShiftUpVelocity,
		pGearRatio->fShiftDownVelocity, gasPedal);
	if (shift) {{
		gear = (uint8)(gear + shift);
{reset}		{calls[0]}
	}}""")
    old = _between(text, "float targetVelocity = Gears[gear].fMaxVelocity*speedMul*fCheat;",
                   "fAcceleration = 0.0f;") + "fAcceleration = 0.0f;"
    text = _once(text, old, """\
fAcceleration = RncVehicleDrive(fVelocity, Gears[gear].fMaxVelocity, speedMul,
			fEngineAcceleration, accelMul, fCheat, gasPedal, CTimer::GetTimeStep());""")
    if key == "openlcs":
        old = _captures(text, r"fAcceleration = fEngineAcceleration\*CTimer::GetTimeStep\(\)\*.*?;")
        scale = _captures(old, r"\*([\d.]+f)\*accelMul")
        text = _once(text, old, "fAcceleration = RncVehicleDriveScaled(fEngineAcceleration, "
                     f"CTimer::GetTimeStep(), {scale}, accelMul, gasPedal, fCheat, nitroMult, 0);")
    return text


def patch(key: str, root: Path) -> None:
    if key not in {"iii", "vc", "openlcs", "sa"}:
        raise ValueError(f"Unsupported vehicle source: {key}")
    paths = ("Game/Core/Physical.cpp", "Game/Vehicles/Transmission.cpp") if key == "sa" else (
        "entities/Physical.cpp", "vehicles/Transmission.cpp")
    changes = {}
    for relative, transform in zip(paths, (_suspension, _transmission)):
        path = root / "src" / relative
        raw = path.read_bytes()
        text = raw.decode("latin1").replace("\r\n", "\n")
        if '#include "VehicleCore.h"' in text:
            continue
        include = f'#include "{path.stem}.h"'
        text = _once(text, include, include + '\n#include "VehicleCore.h"')
        text = transform(text, key)
        changes[path] = text.replace("\n", "\r\n" if b"\r\n" in raw else "\n").encode("latin1")
    for path, data in changes.items():
        path.write_bytes(data)
