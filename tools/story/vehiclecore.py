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
    if len(matches) != count or len(set(matches)) != 1:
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
            old = _between(text, "    float fCompression = (1.0f - fCompressionRatio);", "    CVector vecForce =")
            weight, flip = "1.0f", ""
            if order == "RNC_SPRING_NORMAL":
                heavy = _captures(old, r"fImpulseMagnitude \*= ([\d.]+f);")
                weight = f"m_nPhysicalFlags.bExtraHeavy ? {heavy} : 1.0f"
                flip = _between(old, "    if (DotProduct(", "    float timeStep =")
            if product.format(k=scale) not in old:
                raise ValueError("Unexpected spring calculation")
            text = _once(text, old, f"""    if (!RncVehicleSpring({order}, CTimer::GetTimeStep(), PHYSICAL_SPRING_MAX_TIMESTEP,
                          fCompressionRatio, m_fMass, fSpringStrength, fSuspensionBias,
                          {scale}, 1.0f, {weight}, &fImpulseMagnitude))
        return true;
{flip}""")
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

    # A port may expose the impulse by reference for the next damping pass.
    for _ in range({"iii": 1, "vc": 2, "openlcs": 3}[key]):
        old = _between(text, "\tfloat compression = 1.0f - springRatio;", "\t\tApplyMoveForce(")
        scale, gain = _captures(old, r"(-?GRAVITY)\*m_fMass\*step \* springConst \* compression \* bias\*([\d.]+f)")
        limit = _captures(old, r"Min\(CTimer::GetTimeStep\(\), ([\d.]+f)\)")
        weight, flip = "1.0f", ""
        if "bIsHeavy" in old:
            weight = "bIsHeavy ? " + _captures(old, r"impulse \*= ([\d.]+f);") + " : 1.0f"
            flip = _between(old, "\t\tif(DotProduct(", "\t\tfloat step =")
        local = "\tfloat impulse;\n" if "float impulse =" in old else ""
        text = _once(text, old, local + f"""	if (RncVehicleSpring(RNC_SPRING_GRAVITY, CTimer::GetTimeStep(), {limit}, springRatio,
		m_fMass, springConst, bias, {scale}, {gain}, {weight}, &impulse)) {{
{flip}""")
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


def _curve(text, key):
    if key != "sa":
        old = _between(text, "float speedMul, accelMul;", "if(cheat)")
        reverse = _captures(old, r"2G_BOOST\) \? ([\d.]+f) : 1.0f;")
        first, combined = _captures(old, r"1G_BOOST\) \? ([\d.]+f) : ([\d.]+f);")
        second = _captures(old, r"if\(gear == 2\)\s+accelMul = ([\d.]+f);")
        gain = _captures(old, r"speedMul = ([\d.]+f)\*sq\(f\)")
        if "gear == 1){\n" not in old or f"accelMul = {first};" not in old:
            raise ValueError("Unexpected first gear boost")
        text = _once(text, old, f"""float speedMul, accelMul;
    const RncGearCurve curve = {{RNC_TORQUE_STEPPED, {reverse}, {first}, {second}, 1.0f, {combined}, {gain}}};
    RncVehicleTorque(&curve, gear, nNumberOfGears, Flags & HANDLING_1G_BOOST,
                     Flags & HANDLING_2G_BOOST, &speedMul, &accelMul);
    """)
    if key == "openlcs":
        old = _between(text, "\tfloat accelMul;\n", "\tfCheat = 1.0f;")
        reverse = _captures(old, r"gear == 0\)\{\s+accelMul = ([\d.]+f);")
        first, second, normal = re.findall(r"SQR\(f\)\*([\d.]+f) \+ 1.0f", old)
        text = _once(text, old, f"""    float speedMul, accelMul;
    const RncGearCurve curve = {{RNC_TORQUE_SQUARED, {reverse}, {first}, {second}, {normal}, 0, 0}};
    RncVehicleTorque(&curve, gear, nNumberOfGears, Flags & HANDLING_1G_BOOST,
                     Flags & HANDLING_2G_BOOST, &speedMul, &accelMul);
""")
    if key == "sa":
        old = _between(text, "    float fMult, fScale;", "    fCheat = 1.0f;")
        reverse = _captures(old, r"nCurrentGear < 1\)\s+\{\s+fMult = 1.0f;\s+fScale = ([\d.]+f);")
        first, second, normal = re.findall(r"1.0f \+ ([\d.]+f) \* fMult \* fMult", old)
        text = _once(text, old, f"""    float fMult, fScale;
    const RncGearCurve curve = {{RNC_TORQUE_WEIGHTED, {reverse}, {first}, {second}, {normal}, 0, 0}};
    RncVehicleTorque(&curve, nCurrentGear, m_nNumberOfGears, m_nFlags & HF_1GEAR_BOOST,
                     m_nFlags & HF_2GEAR_BOOST, &fMult, &fScale);
""")
    return text


def _inertia(text, key):
    if key == "sa":
        text = _once(text, "    float fVal;\n    fAcceleration = RncVehicleDriveScaled",
                     "    fAcceleration = RncVehicleDriveScaled")
        old = _between(text, "    if (pEngineRevs && pEngineForce)", "    return fAcceleration;")
        floor = _captures(old, r"\*pEngineForce = ([\d.]+f);")
        limit = _captures(old, r"static float MAX_SPEED_LIMIT_RANGE = ([\d.]+f);")
        return _once(text, old, f"""    if (pEngineRevs && pEngineForce) {{
        const float scale = nFasterCheat == TRANSMISSION_CHEAT_AI ? TRANSMISSION_AI_CHEAT_INERTIA_MULT :
                            nFasterCheat == TRANSMISSION_CHEAT_NITROS ? TRANSMISSION_NITROS_INERTIA_MULT : 1.0f;
        const float step = CTimer::GetTimeStep();
        const float keep = nDriveWheelsOnGround ? CMaths::Pow(TRANSMISSION_SMOOTHER_FRAC_PER_TIME_STEP, step) : 0.0f;
        const RncEngineInput engine = {{
            fVelocity, m_fMaxVelocity, ratio.fChangeUpVelocity, ratio.fChangeDownVelocity, CHANGE_UP_RATIO,
            fThrottleSetting, step, m_fEngineInertia, TRANSMISSION_FREE_ACCELERATION,
            {floor}, scale, ENGINE_INERTIA_FRAME_TIME_STEP, keep,
            nCurrentGear, m_nNumberOfGears, nDriveWheelsOnGround, 1
        }};
        fAcceleration = RncVehicleInertia(&engine, fAcceleration, pEngineRevs, pEngineForce);
    }}
    static float MAX_SPEED_LIMIT_RANGE = {limit};
    fAcceleration = RncVehicleLimiter(fAcceleration, fVelocity, ratio.fMaxVelocity, fCheat, MAX_SPEED_LIMIT_RANGE);
""")
    if key == "openlcs":
        old = _between(text, "\tif(inertiaVar1 != nil && inertiaVar2 != nil)", "\treturn fAcceleration;")
        floor = _captures(old, r"\*inertiaVar2 = ([\d.]+f);")
        ratio = _captures(old, r"nNumberOfGears\)\*\(1.0f-([\d.]+f)\)", 4)
        limit = _captures(old, r"\)/([\d.]+f), 1.0f\);", 2)
        ai, nitro = re.findall(r"if\(cheat == (\d+)\)", old)
        return _once(text, old, f"""    if (inertiaVar1 != nil && inertiaVar2 != nil) {{
        const float scale = cheat == {ai} ? TRANSMISSION_AI_CHEAT_INERTIA_MULT :
                            cheat == {nitro} ? TRANSMISSION_NITROS_INERTIA_MULT : 1.0f;
        const RncEngineInput engine = {{
            fVelocity, fMaxVelocity, pGearRatio->fShiftUpVelocity, pGearRatio->fShiftDownVelocity, {ratio},
            gasPedal, CTimer::GetTimeStep(), fEngineInertia, TRANSMISSION_FREE_ACCELERATION,
            {floor}, scale, 1.0f, TRANSMISSION_SMOOTHER_FRAC,
            gear, nNumberOfGears, nDriveWheels, 0
        }};
        fAcceleration = RncVehicleInertia(&engine, fAcceleration, inertiaVar1, inertiaVar2);
    }}
    fAcceleration = RncVehicleLimiter(fAcceleration, fVelocity, Gears[gear].fMaxVelocity, fCheat, {limit});
""")
    return text


def _bias(match):
    neutral, rhs = match.groups()
    compact = rhs.replace(" ", "")
    if compact.startswith("(") and compact.endswith(")"):
        compact = compact[1:-1]
    scale = re.match(r"[\d.]+f", compact)[0]
    value = compact[len(scale):]
    if value.startswith("*(1.0f-") and value.endswith(")"):
        mode, value = "RNC_BIAS_REAR", value[len("*(1.0f-"):-1]
    elif value.startswith("-" + scale + "*"):
        mode, value = "RNC_BIAS_SCALED_COMPLEMENT", value[len(scale) + 2:]
    elif value.startswith("-"):
        mode, value = "RNC_BIAS_COMPLEMENT", value[1:]
    elif value.startswith("*"):
        mode, value = "RNC_BIAS_FRONT", value[1:]
    else:
        raise ValueError(f"Unknown axle bias: {rhs}")
    if value not in {"pHandling->fBrakeBias", "pHandling->fTractionBias", "tractionBiasFront", "FRONT_TRAC_BIAS"}:
        raise ValueError(f"Unknown axle input: {value}")
    return f"RncVehicleBias({neutral}, {value}, {scale}, {mode});"


def _axles(text, key):
    text = _once(text, "m_fBrakePedal * pHandling->fBrakeDeceleration * CTimer::GetTimeStep()",
                 "RncVehicleBrake(m_fBrakePedal, pHandling->fBrakeDeceleration, CTimer::GetTimeStep())")
    text, count = re.subn(r"(neutralHandling|bNeutralHandling) \? 1.0f : ([^;\n]+);", _bias, text)
    if count != 4:
        raise ValueError("Unexpected brake/traction bias count")
    if key == "sa":
        old = "1.0f - m_fSuspensionLength[i] / m_fLineLength[i]"
        new = "RncVehicleRadius(m_fSuspensionLength[i], m_fLineLength[i])"
        pattern = r"\((m_aWheelRatios\[i\]|aWheelRatios\[i\]) - (ratio|tempRatio|fDummy1)\) / \(1.0f - \2\)"
        text = text.replace("oldRatio + (1.0f - oldRatio) * m_aRatioHistory[i]",
                            "RncVehicleTravel(m_aRatioHistory[i], oldRatio, 1)")
    else:
        old = "1.0f - m_aSuspensionSpringLength[i]/m_aSuspensionLineLength[i]"
        new = "RncVehicleRadius(m_aSuspensionSpringLength[i], m_aSuspensionLineLength[i])"
        pattern = r"\((m_aSuspensionSpringRatio\[i\])-(wheelRadius)\)/\(1.0f-\2\)"
    text, count = re.subn(pattern, r"RncVehicleTravel(\1, \2, 0)", text)
    if not count or count + text.count("RncVehicleTravel(m_aRatioHistory") != text.count(old):
        raise ValueError("Unexpected spring travel conversion")
    return text.replace(old, new)


def patch(key: str, root: Path) -> None:
    if key not in {"iii", "vc", "openlcs", "sa"}:
        raise ValueError(f"Unsupported vehicle source: {key}")
    paths = ("Game/Core/Physical.cpp", "Game/Vehicles/Transmission.cpp") if key == "sa" else (
        "entities/Physical.cpp", "vehicles/Transmission.cpp")
    folders = "Game/Vehicles" if key == "sa" else "vehicles"
    bindings = [(paths[0], _suspension), (paths[1], _transmission), (folders + "/Automobile.cpp", _axles)]
    if key != "iii":
        bindings.append((folders + "/Bike.cpp", _axles))
    changes = {}
    for relative, transform in bindings:
        path = root / "src" / relative
        raw = path.read_bytes()
        text = raw.decode("latin1").replace("\r\n", "\n")
        if '#include "VehicleCore.h"' in text:
            continue
        include = f'#include "{path.stem}.h"'
        text = _once(text, include, include + '\n#include "VehicleCore.h"')
        text = transform(text, key)
        if transform is _transmission:
            text = _inertia(_curve(text, key), key)
        changes[path] = text.replace("\n", "\r\n" if b"\r\n" in raw else "\n").encode("latin1")
    for path, data in changes.items():
        path.write_bytes(data)
