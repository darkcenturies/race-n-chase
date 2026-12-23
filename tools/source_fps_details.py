"""Additional native timing fixes, with explicit pinned source-site counts."""

NAMES = {'Fire.cpp', 'Fire.h', 'PedIK.cpp', 'PlayerPed.cpp', 'Automobile.cpp', 'Vehicle.cpp', 'Pad.cpp'}

def patch_fps_details(name, source):
    if name not in NAMES:
        return source
    def edit(before, after, count=1):
        nonlocal source
        if source.count(before) != count:
            raise ValueError('Pinned FPS detail differs: '+name+' '+before[:90])
        source = source.replace(before, after)
    if name == 'Fire.h':
        edit('\tfloat m_fStrength;', '\tfloat m_fStrength;\n\tuint8 m_nLightIntensity; // native cached 30 FPS fire flicker')
    elif name == 'Fire.cpp':
        edit('\tm_nNextTimeToAddFlames = 0;', '\tm_nNextTimeToAddFlames = 0;\n\tm_nLightIntensity = 64;')
        edit('fire->m_nNextTimeToAddFlames = 0;', 'fire->m_nNextTimeToAddFlames = 0;\n\t\tfire->m_nLightIntensity = 64;', 3)
        # Fire smoke is tick-gated by AddParticle. Advance its emitting timer
        # only on the same tick, retaining the reference flame/smoke pair.
        edit('if (CTimer::GetTimeInMilliseconds() > m_nNextTimeToAddFlames) {',
             'if (ExtendedTick(FrEffects) && CTimer::GetTimeInMilliseconds() > m_nNextTimeToAddFlames) {')
        edit('nRandNumber = CGeneral::GetRandomNumber() & 127;',
             'if (ExtendedTick(FrEffects)) m_nLightIntensity = CGeneral::GetRandomNumber() & 127;\n\t\tnRandNumber = m_nLightIntensity;')
    elif name == 'PedIK.cpp':
        start = source.index('CPedIK::MoveLimb(')
        end = source.index('\nbool\nCPedIK::RestoreGunPosn', start)
        body = source[start:end]
        if body.count('moveInfo.yawD') != 6 or body.count('moveInfo.pitchD') != 6:
            raise ValueError('Pinned IK angle steps differ')
        body = body.replace('moveInfo.yawD', 'yawStep').replace('moveInfo.pitchD', 'pitchStep')
        body = body.replace('{\n', '{\n\tconst float yawStep = moveInfo.yawD * ExtendedFrames(FrPedestrians);\n\tconst float pitchStep = moveInfo.pitchD * ExtendedFrames(FrPedestrians);\n', 1)
        source = source[:start] + body + source[end:]
    elif name == 'PlayerPed.cpp':
        edit('''#ifdef EX_PC_WALK // Implementation
		if (CPad::GetPad(0)->GetPedWalk())
			m_fMoveSpeed /= 2;
#endif

		float maxAcc = 0.07f * CTimer::GetTimeStep();''', '''		float maxAcc = 0.07f * CTimer::GetTimeStep();
#ifdef EX_PC_WALK // Implementation
		if (CPad::GetPad(0)->GetPedWalk()) {
			m_fMoveSpeed *= ExtendedDecay(FrPedestrians, .5f);
			if (ExtendedFrameRate(FrPedestrians)) maxAcc = gta2k::WalkAcceleration(CTimer::GetTimeStep());
		}
#endif''')
    elif name == 'Automobile.cpp':
        edit('0.2f*CTimer::GetTimeStep();', '(ExtendedFrameRate(FrVehicles) ? gta2k::SteeringBlend(CTimer::GetTimeStep()) : .2f*CTimer::GetTimeStep());', 2)
        edit('m_aWheelPosition[i] += (wheelPos - m_aWheelPosition[i])*0.75f;',
             'm_aWheelPosition[i] += (wheelPos - m_aWheelPosition[i])*ExtendedBlend(FrVehicles, .75f);')
        edit('m_aWheelSpeed[0]-0.0005f', 'm_aWheelSpeed[0]-.0005f*ExtendedFrames(FrVehicles)')
        edit('m_aWheelSpeed[0] += 0.0001f;', 'm_aWheelSpeed[0] += .0001f*ExtendedFrames(FrVehicles);')
        start = source.index('void CAutomobile::DoHoverAboveSurface(void)')
        end = source.index('\n#endif', start)
        body = source[start:end]
        body = body.replace('{\n', '{\n\tconst float hoverFrames = ExtendedFrames(FrVehicles);\n', 1)
        # Apply*Force accepts impulses, not automatically time-scaled forces.
        # Scale only the force argument, retaining every application point.
        edits = []
        for call in ('ApplyMoveForce(', 'ApplyTurnForce('):
            pos = 0
            while (pos := body.find(call, pos)) != -1:
                begin = pos + len(call); depth = 0; cursor = begin
                while cursor < len(body):
                    ch = body[cursor]
                    if ch == '(' : depth += 1
                    elif ch == ')' and depth: depth -= 1
                    elif depth == 0 and ch in ',)': break
                    cursor += 1
                edits.append((begin, cursor)); pos = cursor + 1
        if len(edits) != 14: raise ValueError('Pinned hover impulse count differs: '+str(len(edits)))
        for begin,end_arg in sorted(edits, reverse=True):
            body = body[:begin]+'('+body[begin:end_arg]+')*hoverFrames'+body[end_arg:]
        body = body.replace('(-m_vecMoveSpeed * 100.0f)*hoverFrames',
                            '-m_vecMoveSpeed * m_fMass * ExtendedBlend(FrVehicles, 100.0f/m_fMass)')
        body = body.replace('m_vecTurnSpeed *= 0.9f;', 'm_vecTurnSpeed *= ExtendedDecay(FrVehicles, .9f);')
        source = source[:start]+body+source[end:]
    elif name == 'Vehicle.cpp':
        edit('ApplyTurnForce(fStabiliseSpeed * m_fTurnMass * GetRight(), GetUp());',
             'ApplyTurnForce(fStabiliseSpeed * m_fTurnMass * GetRight() * ExtendedFrames(FrVehicles), GetUp());')
        edit('float fResistanceMultiplier = Pow(1.0f / (fSpinSpeedRes * SQR(vecTurnSpeed.z) + 1.0f) * rZ, CTimer::GetTimeStep());',
             '''// Retain the original 30 FPS nested resistance; vary only elapsed time.
		const float yawResistance = ExtendedFrameRate(FrVehicles) ? Pow(vecResistance.z, 50.f/30.f) : rZ;
		float fResistanceMultiplier = Pow(1.0f / (fSpinSpeedRes * SQR(vecTurnSpeed.z) + 1.0f) * yawResistance, CTimer::GetTimeStep());''')
    elif name == 'Pad.cpp':
        edit('if (ShakeDur < CTimer::GetTimeStepInMilliseconds())',
             'if (ExtendedFrameRate(FrEffects))\n\t\t\tShakeDur = ExtendedVibrationDuration(pad, ShakeDur);\n\t\telse if (ShakeDur < CTimer::GetTimeStepInMilliseconds())')
    if name.endswith('.cpp'):
        if '#include "FrameRate.h"' not in source:
            source = '#include "FrameRate.h"\n' + source
        if name in ('Automobile.cpp', 'PlayerPed.cpp'):
            source = '#include "FpsTiming.hpp"\n' + source
    return source
