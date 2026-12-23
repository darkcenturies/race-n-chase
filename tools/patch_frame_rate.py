"""Make 30 FPS frame-based game logic independent of the frame rate.

GTA III's PC version is limited to 30 FPS. Much of its logic counts frames,
rolls per-frame chances or applies per-frame steps. Each site below either
scales by elapsed 30 FPS frames (ExtendedFrames/ExtendedDecay) or runs once per
30 FPS game frame (ExtendedTick/ExtendedTickCounter). With a group disabled the
helpers return the original per-frame values, so the original code runs.
"""

INCLUDE = '#include "FrameRate.h"\n'
# [HighFrameRate] switches, in the order of ExtendedFrameRateGroup in src/FrameRate.h.
FRAME_RATE_GROUPS = (
    ('Vehicles', 'Engine damage, settling, airborne wheels, doors, horns and sirens, boats, helicopters and plane crashes.'),
    ('Pedestrians', 'Walking car pushes, ground support, impact compensation, fades, stuck detection, chats, attractors, footprints, dives and pedestrian/traffic creation attempts.'),
    ('Weapons', 'First-person M16 fire rate and water cannon stream length and pushes.'),
    ('Camera', 'Controller look speed, fade re-centring, speed smoothing and mode transitions.'),
    ('Effects', 'Particle growth, fades and emitters; weather, explosions, LED boards and screen droplets.'),
    ('Audio', 'Engine sound acceleration and pitch, radio retuning and mission speech timeouts.'),
    ('Interface', 'Money counter, HUD flashes, pager, paused map navigation and photo mode keys.'),
)
patched = set()


def edit(name, source, before, after, counts):
    found = source.count(before)
    if found not in counts:
        raise ValueError(f'Pinned frame-rate site differs in {name} ({found}): {before[:80]!r}')
    return source.replace(before, after)


def patch_frame_rate(name, source):
    patcher = PATCHES.get(name)
    if patcher is None:
        return source
    if name in patched:
        raise ValueError('Duplicate frame-rate source file: ' + name)
    patched.add(name)
    source = patcher(name, source)
    # Insert below the first include, keeping the Apple patch's first-line contexts intact.
    marker = '#include "PhotoMode.h"\n' if name == 'PhotoMode.cpp' else '#include "common.h"\n'
    if source.count(marker) != 1:
        raise ValueError('Pinned first include differs in ' + name)
    return source.replace(marker, marker + INCLUDE, 1)


def timer(name, s):
    # Both FIX_BUGS variants (photo mode on/off) feed the 30 FPS game clock.
    return edit(name, s, '\tm_FrameCounter++;\n}\n break;',
                '\tm_FrameCounter++;\n\tExtendedFrameRateUpdate(dblUpdInMs);\n}\n break;', (2,))


def physical(name, s):
    # Walking velocity is restored by CPed::UpdatePosition each render frame.
    # Transfer that sustained push to the car at the original 30 FPS cadence,
    # in both solver orders. Keep the ped's separating response every frame.
    # A vehicle moving into the ped is an impact, not a walking push: never gate
    # its impulse or the damage record, even on a non-tick frame.
    before='\t\t\timpulseB = -(eB - speedB) * mB;\n\t\t\tCVector fA = colpoint.normal*(impulseA/massFactorA);'
    if s.count(before)!=3:raise ValueError('Pinned mixed collision branches differ')
    replacements=(
        '''\t\t\tif(ExtendedFrameRate(FrPedestrians) && A->IsPed() && B->IsVehicle() &&
               (((CPed*)A)->bIsStanding || ((CPed*)A)->bWasStanding) && speedB <= 0.0f &&
               DotProduct(CVector(((CPed*)A)->m_moved.x, ((CPed*)A)->m_moved.y, 0.0f), colpoint.normal) < 0.0f &&
               !ExtendedTick(FrPedestrians)) impulseB = 0.0f;
''',
        '''\t\t\tif(ExtendedFrameRate(FrPedestrians) && A->IsVehicle() && B->IsPed() &&
               (((CPed*)B)->bIsStanding || ((CPed*)B)->bWasStanding) && speedA >= 0.0f &&
               DotProduct(CVector(((CPed*)B)->m_moved.x, ((CPed*)B)->m_moved.y, 0.0f), colpoint.normal) > 0.0f &&
               !ExtendedTick(FrPedestrians)) impulseA = 0.0f;
''', '')
    parts=s.split(before)
    s=parts[0]+''.join(before.split('\n\t\t\tCVector')[0]+'\n'+extra+
        '\t\t\tCVector'+before.split('\n\t\t\tCVector')[1]+part for extra,part in zip(replacements,parts[1:]))
    # Objects and peds fall asleep after ten 30 FPS frames below the 30 FPS speed limit.
    s = edit(name, s, '\t\t\tfloat step = CTimer::GetTimeStep() * 0.003f;',
             '\t\t\tfloat step = (ExtendedFrameRate(FrVehicles) ? 50.0f/30.0f : CTimer::GetTimeStep()) * 0.003f;', (1,))
    s = edit(name, s, '\t\t\t\tm_nStaticFrames++;\n\t\t\t\tif(m_nStaticFrames > 10){',
             '\t\t\t\tif(ExtendedTick(FrVehicles)) m_nStaticFrames++;\n\t\t\t\tif(m_nStaticFrames > 10){', (1,))
    s = edit(name, s, '\t\tm_vecTurnSpeed *= 0.99f;', '\t\tm_vecTurnSpeed *= ExtendedDecay(FrVehicles, 0.99f);', (1,))
    # Sliding contact sparks are emitted once per 30 FPS frame.
    return edit(name, s, '\t\t\tif(fOtherSpeed > 0.1f &&\n\t\t\t   colpoint.surfaceB != SURFACE_GRASS',
                '\t\t\tif(fOtherSpeed > 0.1f && ExtendedTick(FrEffects) &&\n\t\t\t   colpoint.surfaceB != SURFACE_GRASS', (1,))


def automobile(name, s):
    v = (64,)
    # Settling: 30 FPS speed limits, distance per 30 FPS frame and ten 30 FPS frames.
    s = edit(name, s, 'm_vecMoveSpeedAvg.MagnitudeSqr() <= sq(moveSpeedLimit*CTimer::GetTimeStep()) &&\n'
             '\t\t   m_vecTurnSpeedAvg.MagnitudeSqr() <= sq(turnSpeedLimit*CTimer::GetTimeStep()) &&\n'
             '\t\t   m_fDistanceTravelled < distanceLimit ||',
             'm_vecMoveSpeedAvg.MagnitudeSqr() <= sq(moveSpeedLimit*(ExtendedFrameRate(FrVehicles) ? 50.0f/30.0f : CTimer::GetTimeStep())) &&\n'
             '\t\t   m_vecTurnSpeedAvg.MagnitudeSqr() <= sq(turnSpeedLimit*(ExtendedFrameRate(FrVehicles) ? 50.0f/30.0f : CTimer::GetTimeStep())) &&\n'
             '\t\t   m_fDistanceTravelled < distanceLimit*ExtendedFrames(FrVehicles) ||', v)
    s = edit(name, s, '\t\t\tm_nStaticFrames++;\n\n\t\t\tif(m_nStaticFrames > 10 || makeStatic)',
             '\t\t\tif(ExtendedTick(FrVehicles)) m_nStaticFrames++;\n\n\t\t\tif(m_nStaticFrames > 10 || makeStatic)', v)
    # The native low-speed stop cancels each high-FPS gravity increment at
    # a wreck's airborne apex. Only supported cars may take this shortcut;
    # the independent Vehicles switch preserves the native disabled path.
    s = edit(name, s, '\t}else if(!skipPhysics &&\n\t         (m_fGasPedal == 0.0f && brake == 0.0f || GetStatus() == STATUS_WRECKED)){',
             '\t}else if(!skipPhysics && (!ExtendedFrameRate(FrVehicles) || m_nWheelsOnGround > 0) &&\n\t         (m_fGasPedal == 0.0f && brake == 0.0f || GetStatus() == STATUS_WRECKED)){', (1,64))
    # Spawn fade-in and despawn fade-out step once per 30 FPS frame.
    s = edit(name, s, '\tif(bFadeOut){\n\t\tclumpAlpha -= 8;', '\tif(bFadeOut){\n\t\tif(ExtendedTick(FrVehicles)) clumpAlpha -= 8;', v)
    s = edit(name, s, '\t}else if(clumpAlpha < 255){\n\t\tclumpAlpha += 16;',
             '\t}else if(clumpAlpha < 255){\n\t\tif(ExtendedTick(FrVehicles)) clumpAlpha += 16;', v)
    # A badly damaged engine loses 2 health per 30 FPS frame until it catches fire.
    s = edit(name, s, 'm_fHealth > 250.0f)\n\t\tm_fHealth -= 2.0f;', 'm_fHealth > 250.0f)\n\t\tm_fHealth -= 2.0f*ExtendedFrames(FrVehicles);', v)
    # Airborne wheels: wheel speed is an angle per 30 FPS frame.
    for wheel in ('FRONT_LEFT', 'FRONT_RIGHT', 'REAR_LEFT', 'REAR_RIGHT'):
        w = f'm_aWheelSpeed[CARWHEEL_{wheel}]'
        s = edit(name, s, f'{w} -= 0.2f;', f'{w} -= 0.2f*ExtendedFrames(FrVehicles);', v)
        s = edit(name, s, f'{w} += 0.1f;', f'{w} += 0.1f*ExtendedFrames(FrVehicles);', v)
        s = edit(name, s, f'{w} *= 0.95f;', f'{w} *= ExtendedDecay(FrVehicles, 0.95f);', v)
        s = edit(name, s, f'm_aWheelRotation[CARWHEEL_{wheel}] += {w};',
                 f'm_aWheelRotation[CARWHEEL_{wheel}] += {w}*ExtendedFrames(FrVehicles);', v)
    # Grounded wheels store the same per-30 FPS-frame angle for the airborne code.
    s = edit(name, s, '\t\t\tm_aWheelRotation[i] += m_aWheelSpeed[i];\n\t\t}\n\t}',
             '\t\t\tm_aWheelRotation[i] += m_aWheelSpeed[i];\n'
             '\t\t\tif(ExtendedFrames(FrVehicles) > 0.0f) m_aWheelSpeed[i] /= ExtendedFrames(FrVehicles);\n\t\t}\n\t}', (4,))
    # Comedy controls change state with a per-frame chance.
    s = edit(name, s, '\t\tint rnd = CGeneral::GetRandomNumber() % 10;',
             '\t\tint rnd = ExtendedTick(FrVehicles) ? CGeneral::GetRandomNumber() % 10 : 9;', (1,))
    # Hydraulic bounce sequences are counted in 30 FPS frames.
    s = edit(name, s, '\t\t}else{\n\t\t\tm_hydraulicState++;\n\t\t}',
             '\t\t}else if(ExtendedTick(FrVehicles)){\n\t\t\tm_hydraulicState++;\n\t\t}', (1,))
    s = edit(name, s, '\t\t\tm_hydraulicState--;', '\t\t\tif(ExtendedTick(FrVehicles)) m_hydraulicState--;', (1,))
    s = edit(name, s, '\t\t\tif(m_hydraulicState < 104){', '\t\t\tif(m_hydraulicState < 104 && ExtendedTick(FrVehicles)){', (1,))
    # Horn history advances per 30 FPS frame, so a horn tap toggles the siren once.
    s = edit(name, s, 'm_bSirenOrAlarm = !m_bSirenOrAlarm;', 'if(ExtendedTick(FrVehicles)) m_bSirenOrAlarm = !m_bSirenOrAlarm;', (128,))
    # AI horn blasts last 45 30 FPS frames; annoyed drivers react once per 30 FPS frame.
    s = edit(name, s, '\tif(m_nCarHornTimer != 0)\n\t\tm_nCarHornTimer--;',
             '\tif(m_nCarHornTimer != 0 && ExtendedTick(FrVehicles))\n\t\tm_nCarHornTimer--;', (1,))
    s = edit(name, s, '\tif(m_nCarHornTimer != 0)\n\t\treturn;', '\tif(m_nCarHornTimer != 0 || !ExtendedTick(FrVehicles))\n\t\treturn;', (1,))
    # Continuous emitters: burning car, rain on the roof, burst rims and puddle spray.
    s = edit(name, s, '\t\t// Car is on fire\n\n\t\tCParticle::AddParticle(PARTICLE_CARFLAME, damagePos,',
             '\t\t// Car is on fire\n\n\t\tif(ExtendedTick(FrEffects)){\n\t\tCParticle::AddParticle(PARTICLE_CARFLAME, damagePos,', v)
    s = edit(name, s, '\t\tCParticle::AddParticle(PARTICLE_ENGINE_SMOKE2, damagePos, CVector(0.0f, 0.0f, 0.0f), nil, 0.5f);\n',
             '\t\tCParticle::AddParticle(PARTICLE_ENGINE_SMOKE2, damagePos, CVector(0.0f, 0.0f, 0.0f), nil, 0.5f);\n\t\t}\n', v)
    s = edit(name, s, '\t\t\tn = 6.0f*CWeather::Rain;\n\t\t\tfor(j = 0; j <= n; j++)',
             '\t\t\tn = ExtendedTick(FrEffects) ? 6.0f*CWeather::Rain : -1;\n\t\t\tfor(j = 0; j <= n; j++)', (32,))
    s = edit(name, s, 'if(Damage.GetWheelStatus(i) == WHEEL_STATUS_BURST && m_aSuspensionSpringRatioPrev[i] < 1.0f){',
             'if(Damage.GetWheelStatus(i) == WHEEL_STATUS_BURST && m_aSuspensionSpringRatioPrev[i] < 1.0f && ExtendedTick(FrEffects)){', (16,))
    s = edit(name, s, '\t\t\t\tif(fSpeed > sq(0.05f)){\n\t\t\t\t\tfSpeed = Sqrt(fSpeed);',
             '\t\t\t\tif(fSpeed > sq(0.05f) && ExtendedTick(FrEffects)){\n\t\t\t\t\tfSpeed = Sqrt(fSpeed);', (1,))
    s = edit(name, s, '\t\t\t\t\tif((CTimer::GetFrameCounter() & 0xF) == 0)\n\t\t\t\t\t\tDMAudio.PlayOneShot(m_audioEntityId, SOUND_CAR_SPLASH',
             '\t\t\t\t\tif((ExtendedTickCounter(FrEffects) & 0xF) == 0)\n\t\t\t\t\t\tDMAudio.PlayOneShot(m_audioEntityId, SOUND_CAR_SPLASH', (1,))
    return s


def boat(name, s):
    one = (1,)
    # Throttle, brake and steering ease towards the pad by a fraction per 30 FPS frame.
    for value, before in (('m_fBrake', 'CPad::GetPad(pad)->GetBrake()/255.0f - m_fBrake)*0.1f;'),
                          ('m_fAccelerate', 'CPad::GetPad(pad)->GetAccelerate()/255.0f - m_fAccelerate)*0.1f;'),
                          ('m_fSteeringLeftRight', '-CPad::GetPad(pad)->GetSteeringLeftRight()/128.0f - m_fSteeringLeftRight)*0.2f;')):
        factor = before[-5:-1]
        s = edit(name, s, f'{value} += ({before}', f'{value} += ({before[:-6]}*ExtendedBlend(FrVehicles, {factor});', one)
    # Pitch damping in the water applies its per-frame factor over 30 FPS frames.
    s = edit(name, s, 'float magic = 1.0f/(1000.0f * SQR(m_vecTurnSpeed.x) + 1.0f) * fx;',
             'float magic = ExtendedDecay(FrVehicles, 1.0f/(1000.0f * SQR(m_vecTurnSpeed.x) + 1.0f)) * fx;', one)
    # Submersion change is measured per 30 FPS frame; wave impacts and bow spray
    # depend on it. The impact impulse is applied per elapsed 30 FPS frame.
    s = edit(name, s, 'm_nDeltaVolumeUnderWater = (m_fVolumeUnderWater-m_fPrevVolumeUnderWater)*10000;',
             'm_nDeltaVolumeUnderWater = (m_fVolumeUnderWater-m_fPrevVolumeUnderWater)*10000/Max(ExtendedFrames(FrVehicles), 0.01f);', one)
    s = edit(name, s, 'DMAudio.PlayOneShot(m_audioEntityId, SOUND_CAR_SPLASH, m_nDeltaVolumeUnderWater);',
             'if(ExtendedTick(FrVehicles)) DMAudio.PlayOneShot(m_audioEntityId, SOUND_CAR_SPLASH, m_nDeltaVolumeUnderWater);', one)
    s = edit(name, s, '\t\t\tCVector splashImpulse = speed * m_fMass;', '\t\t\tCVector splashImpulse = speed * m_fMass * ExtendedFrames(FrVehicles);', one)
    s = edit(name, s, '\t\tif(m_nDeltaVolumeUnderWater > 75)', '\t\tif(m_nDeltaVolumeUnderWater > 75 && ExtendedTick(FrEffects))', one)
    s = edit(name, s, '\t\tif(m_nDeltaVolumeUnderWater > 120)', '\t\tif(m_nDeltaVolumeUnderWater > 120 && ExtendedTick(FrEffects))', one)
    # Damage flames, steam and propeller spray are emitted per 30 FPS frame.
    s = edit(name, s, '\t\tif(m_fHealth < 150.0f){\n\t\t\tCParticle::AddParticle(PARTICLE_CARFLAME, smokePos,',
             '\t\tif(m_fHealth < 150.0f){\n\t\t\tif(ExtendedTick(FrEffects)){\n\t\t\tCParticle::AddParticle(PARTICLE_CARFLAME, smokePos,', one)
    s = edit(name, s, '\t\t\tCParticle::AddParticle(PARTICLE_ENGINE_SMOKE2, smokePos2, CVector(0.0f, 0.0f, 0.0f));\n',
             '\t\t\tCParticle::AddParticle(PARTICLE_ENGINE_SMOKE2, smokePos2, CVector(0.0f, 0.0f, 0.0f));\n\t\t\t}\n', one)
    s = edit(name, s, 'if(speedSq < 0.25f && (CTimer::GetFrameCounter() + m_randomSeed) & 1)',
             'if(speedSq < 0.25f && (ExtendedTickCounter(FrEffects) + m_randomSeed) & 1)', one)
    s = edit(name, s, '\t\t\t\t\tif(m_fGasPedal > 0.0f){\n\t\t\t\t\t\tif(GetStatus() == STATUS_PLAYER){',
             '\t\t\t\t\tif(m_fGasPedal > 0.0f && ExtendedTick(FrEffects)){\n\t\t\t\t\t\tif(GetStatus() == STATUS_PLAYER){', one)
    s = edit(name, s, '}else if((CTimer::GetFrameCounter() + m_randomSeed) & 1){',
             '}else if((ExtendedTickCounter(FrEffects) + m_randomSeed) & 1){', one)
    # The rotating radar dish turns by a fixed angle per 30 FPS frame.
    return edit(name, s, '\tm_fMovingRotation += 0.05f;', '\tm_fMovingRotation += 0.05f*ExtendedFrames(FrVehicles);', one)


def door(name, s):
    # Swing velocity accumulates velocity changes; damping and the angle step
    # are per 30 FPS frame.
    return edit(name, s, '\tif(Abs(fSpeedDiff) > 0.002f)\n\t\tm_fAngVel += fSpeedDiff;\n\tm_fAngVel *= 0.945f;\n'
                '\tm_fAngVel = Clamp(m_fAngVel, -0.3f, 0.3f);\n\n\tm_fAngle += m_fAngVel;',
                '\tif(Abs(fSpeedDiff) > 0.002f*ExtendedFrames(FrVehicles))\n\t\tm_fAngVel += fSpeedDiff;\n'
                '\tm_fAngVel *= ExtendedDecay(FrVehicles, 0.945f);\n\tm_fAngVel = Clamp(m_fAngVel, -0.3f, 0.3f);\n\n'
                '\tm_fAngle += m_fAngVel*ExtendedFrames(FrVehicles);', (1,))


def heli(name, s):
    one = (1,)
    s = edit(name, s, 'bool force = !!((CTimer::GetFrameCounter() + m_randomSeed) & 8);',
             'bool force = !!((ExtendedTickCounter(FrVehicles) + m_randomSeed) & 8);', one)
    s = edit(name, s, '\t\tif(m_fTargetOffset >= 2.0f)\n\t\t\tm_fTargetOffset -= 2.0f;',
             '\t\tif(m_fTargetOffset >= 2.0f)\n\t\t\tm_fTargetOffset -= 2.0f*ExtendedFrames(FrVehicles);', one)
    s = edit(name, s, '\tm_fRotorRotation += 3.14f/6.5f;', '\tm_fRotorRotation += 3.14f/6.5f*ExtendedFrames(FrVehicles);', one)
    # A shot-down police helicopter spins up by 3% per 30 FPS frame.
    return edit(name, s, '\t\t\t\tpHelis[i]->m_fAngularSpeed *= 1.03f;',
                '\t\t\t\tpHelis[i]->m_fAngularSpeed *= ExtendedDecay(FrVehicles, 1.03f);', one)


def plane(name, s):
    # The explosion sequence of a hit plane is scripted in 30 FPS frames.
    s = edit(name, s, '\tif(m_bHasBeenHit){', '\tif(m_bHasBeenHit && ExtendedTick(FrVehicles)){', (1,))
    s = edit(name, s, 'int frm = CTimer::GetFrameCounter() - m_nFrameWhenHit;',
             'int frm = ExtendedTickCounter(FrVehicles) - m_nFrameWhenHit;', (2,))
    return edit(name, s, 'plane->m_nFrameWhenHit = CTimer::GetFrameCounter();',
                'plane->m_nFrameWhenHit = ExtendedTickCounter(FrVehicles);', (1,))


def player_info(name, s):
    # Upside-down cars catch fire after a count sampled every 32 30 FPS frames.
    s = edit(name, s, '!(CTimer::GetFrameCounter() & 31)) {',
             'ExtendedTick(FrVehicles) && !(ExtendedTickCounter(FrVehicles) & 31)) {', (8,))
    # The money counter rolls by a step per 30 FPS frame.
    return edit(name, s, '\tif (m_nVisibleMoney != m_nMoney) {', '\tif (m_nVisibleMoney != m_nMoney && ExtendedTick(FrInterface)) {', (8,))


def pad(name, s):
    # Horn history holds 30 FPS samples, so tap and hold timing match the original.
    return edit(name, s, '\tif ( ++iCurrHornHistory >= HORNHISTORY_SIZE )\n\t\tiCurrHornHistory = 0;\n\n'
                '\tbHornHistory[iCurrHornHistory] = GetHorn();\n\n\n\tif ( !bDisplayNoControllerMessage )',
                '\tif ( ExtendedTick(FrVehicles) ) {\n\tif ( ++iCurrHornHistory >= HORNHISTORY_SIZE )\n\t\tiCurrHornHistory = 0;\n\n'
                '\tbHornHistory[iCurrHornHistory] = GetHorn();\n\t}\n\n\n\tif ( !bDisplayNoControllerMessage )', (1,))


def car_ai(name, s):
    # Emergency vehicles sound a random horn blast with a 1/256 chance per 30 FPS frame.
    return edit(name, s, 'if ((uint8)(pVehicle->m_randomSeed ^ CGeneral::GetRandomNumber()) == 0xAD)',
                'if (ExtendedTick(FrVehicles) && (uint8)(pVehicle->m_randomSeed ^ CGeneral::GetRandomNumber()) == 0xAD)', (1,))


def car_ctrl(name, s):
    # Traffic makes one creation attempt per 30 FPS frame.
    return edit(name, s, '\t\tif (CountDownToCarsAtStart == 0){\n\t\t\tGenerateOneRandomCar();',
                '\t\tif (CountDownToCarsAtStart == 0){\n\t\t\tif (ExtendedTick(FrPedestrians))\n\t\t\t\tGenerateOneRandomCar();', (1,))


def population(name, s):
    # Pedestrians make one creation attempt per 30 FPS frame.
    return edit(name, s, '\t\t\tif (!CCutsceneMgr::IsRunning()) {\n\t\t\t\tfloat pcdm = PedCreationDistMultiplier();',
                '\t\t\tif (!CCutsceneMgr::IsRunning() && ExtendedTick(FrPedestrians)) {\n\t\t\t\tfloat pcdm = PedCreationDistMultiplier();', (1,))


def object_(name, s):
    # Damaged barrels and petrol pumps disappear with a 1/32 chance per 30 FPS frame.
    return edit(name, s, '&& (CGeneral::GetRandomNumber() & 0x1F) == 10) {',
                '&& ExtendedTick(FrEffects) && (CGeneral::GetRandomNumber() & 0x1F) == 10) {', (1,))


def ped(name, s):
    four = (4,)
    # The player collision solver always probes at least two substeps. Retain
    # the original support reach while walking instead of shrinking it to a
    # few centimetres at high FPS; airborne peds do not use this extension.
    s = edit(name,s,'float gravityEffect = -0.15f * CTimer::GetTimeStep();',
             'float gravityEffect = -0.15f * ExtendedSupportTimeStep(FrPedestrians);',(1,))
    # Animation delta is displacement, damage impulse is based on velocity.
    # Match the original 30 FPS walking compensation at every frame rate.
    s = edit(name,s,'DotProduct(m_vecAnimMoveDelta.y * GetForward(), m_vecDamageNormal)',
             'DotProduct((ExtendedFrameRate(FrPedestrians) ? m_vecAnimMoveDelta.y / Max(ExtendedFrames(FrPedestrians), 0.01f) : m_vecAnimMoveDelta.y) * GetForward(), m_vecDamageNormal)',four)
    # Spawn fade-in and despawn fade-out step once per 30 FPS frame.
    s = edit(name, s, '\t\tif (alpha < 255) {\n\t\t\talpha += 16;', '\t\tif (alpha < 255 && ExtendedTick(FrPedestrians)) {\n\t\t\talpha += 16;', four)
    s = edit(name, s, '\t} else {\n\t\talpha -= 8;', '\t} else if (ExtendedTick(FrPedestrians)) {\n\t\talpha -= 8;', four)
    # A walking pedestrian counts as stuck after fifty 30 FPS frames without progress.
    s = edit(name, s, '\t\telse if (m_panicCounter < 50)\n\t\t\t++m_panicCounter;',
             '\t\telse if (m_panicCounter < 50 && ExtendedTick(FrPedestrians))\n\t\t\t++m_panicCounter;', four)
    s = edit(name, s, '\t\t\t\tif (m_nPedStateTimer)\n\t\t\t\t\tm_nPedStateTimer--;',
             '\t\t\t\tif (m_nPedStateTimer && ExtendedTick(FrPedestrians))\n\t\t\t\t\tm_nPedStateTimer--;', four)
    # Chat partners switch between talking and listening with a per-frame chance.
    s = edit(name, s, '\tif (bIsTalking) {\n\t\tif (CGeneral::GetRandomNumber() < 512) {',
             '\tif (!ExtendedTick(FrPedestrians)) {\n\t} else if (bIsTalking) {\n\t\tif (CGeneral::GetRandomNumber() < 512) {', (1,))
    # Attractors such as phones and stalls are considered every eighth 30 FPS frame.
    s = edit(name, s, 'if ((CTimer::GetFrameCounter() + (m_randomSeed % 256)) & 7 || CTimer::GetTimeInMilliseconds() <= m_chatTimer) {',
             'if (!ExtendedTick(FrPedestrians) || (ExtendedTickCounter(FrPedestrians) + (m_randomSeed % 256)) & 7 || CTimer::GetTimeInMilliseconds() <= m_chatTimer) {', (1,))
    s = edit(name, s, '\t\t\tm_bloodyFootprintCountOrDeathTime--;',
             '\t\t\tif (ExtendedTick(FrPedestrians)) m_bloodyFootprintCountOrDeathTime--;', (2,))
    # Blood pools, severed-limb spurts, wading spray and rain on heads per 30 FPS frame.
    s = edit(name, s, '\t\t\t\t\tif (!(CTimer::GetFrameCounter() & 3)) {',
             '\t\t\t\t\tif (ExtendedTick(FrEffects) && !(ExtendedTickCounter(FrEffects) & 3)) {', four)
    s = edit(name, s, '(CTimer::GetFrameCounter() & 7) > 3) {', 'ExtendedTick(FrEffects) && (ExtendedTickCounter(FrEffects) & 7) > 3) {', (8,))
    s = edit(name, s, 'if (pedSpeed > 0.03f && CTimer::GetFrameCounter() % 2 == 0 && pedSpeed > 0.13f) {',
             'if (pedSpeed > 0.03f && ExtendedTick(FrEffects) && ExtendedTickCounter(FrEffects) % 2 == 0 && pedSpeed > 0.13f) {', (2,))
    return edit(name, s, '\tif (CWeather::Rain > 0.3f && TheCamera.SoundDistUp > 15.0f) {',
                '\tif (CWeather::Rain > 0.3f && TheCamera.SoundDistUp > 15.0f && ExtendedTick(FrEffects)) {', (8,))


def player_ped(name, s):
    # The first-person M16 fires once per 30 FPS frame while the button is held.
    s = edit(name, s, '\tif (padUsed->GetWeapon()) {\n\t\tCVector firePos(0.0f, 0.0f, 0.6f);',
             '\tif (padUsed->GetWeapon() && ExtendedTick(FrWeapons)) {\n\t\tCVector firePos(0.0f, 0.0f, 0.6f);', (1,))
    return edit(name, s, '\tif (m_nEvadeAmount != 0)\n\t\t--m_nEvadeAmount;',
                '\tif (m_nEvadeAmount != 0 && ExtendedTick(FrPedestrians))\n\t\t--m_nEvadeAmount;', (1,))


def water_cannon(name, s):
    # The stream has 16 points, one added per 30 FPS frame; it pushes peds every
    # fourth 30 FPS frame.
    s = edit(name, s, '\tif (CTimer::GetTimeInMilliseconds() > m_nTimeCreated + WATERCANNON_LIFETIME )',
             '\tif (ExtendedTick(FrWeapons) && CTimer::GetTimeInMilliseconds() > m_nTimeCreated + WATERCANNON_LIFETIME )', (1,))
    return edit(name, s, '\tif ( ((index + CTimer::GetFrameCounter()) & 3) == 0 )',
                '\tif ( ExtendedTick(FrWeapons) && ((index + ExtendedTickCounter(FrWeapons)) & 3) == 0 )', (1,))


def explosion(name, s):
    # Explosion stages advance per 30 FPS frame; their light flicker follows it.
    s = edit(name, s, 'if (CTimer::GetFrameCounter() & 1) {', 'if (ExtendedTickCounter(FrEffects) & 1) {', (2,))
    s = edit(name, s, '\t\t\t\tif (explosion.m_nIteration < 10) {', '\t\t\t\tif (explosion.m_nIteration < 10 && ExtendedTick(FrEffects)) {', (1,))
    s = edit(name, s, '\t\t\t\t\t\tif ((CGeneral::GetRandomNumber() & 0xF) == 0) {',
             '\t\t\t\t\t\tif (ExtendedTick(FrEffects) && (CGeneral::GetRandomNumber() & 0xF) == 0) {', (1,))
    s = edit(name, s, '\t\t\t\t} else if (explosion.m_nIteration & 1) {', '\t\t\t\t} else if (ExtendedTick(FrEffects) && explosion.m_nIteration & 1) {', (1,))
    s = edit(name, s, '\t\t\t\tif (explosion.m_nIteration < 5) {', '\t\t\t\tif (explosion.m_nIteration < 5 && ExtendedTick(FrEffects)) {', (1,))
    return edit(name, s, '\t\t\tif (someTime > 0)\n\t\t\t\texplosion.m_nIteration++;',
                '\t\t\tif (someTime > 0) {\n\t\t\t\tif (ExtendedTick(FrEffects))\n\t\t\t\t\texplosion.m_nIteration++;\n\t\t\t}', (1,))


def projectile_info(name, s):
    # A rocket leaves one smoke puff per 30 FPS frame.
    return edit(name, s, '\t\tif (gaProjectileInfo[i].m_eWeaponType == WEAPONTYPE_ROCKETLAUNCHER) {\n'
                '\t\t\tCParticle::AddParticle(PARTICLE_SMOKE, ms_apProjectile[i]->GetPosition(), CVector(0.0f, 0.0f, 0.0f));',
                '\t\tif (gaProjectileInfo[i].m_eWeaponType == WEAPONTYPE_ROCKETLAUNCHER && ExtendedTick(FrEffects)) {\n'
                '\t\t\tCParticle::AddParticle(PARTICLE_SMOKE, ms_apProjectile[i]->GetPosition(), CVector(0.0f, 0.0f, 0.0f));', (2,))


def special_fx(name, s):
    # Bullet traces shrink and expire in 30 FPS frames.
    s = edit(name, s, 'void CBulletTraces::Update(void)\n{', 'void CBulletTraces::Update(void)\n{\n\tif (!ExtendedTick(FrEffects))\n\t\treturn;', (1,))
    # Ship foam is added and animated per 30 FPS frame.
    s = edit(name, s, '\tCreateFoamAroundObject(pMatrix, 107.0f, 24.1f, 30.5f, 2);',
             '\tif (ExtendedTick(FrEffects))\n\t\tCreateFoamAroundObject(pMatrix, 107.0f, 24.1f, 30.5f, 2);', (1,))
    return edit(name, s, '\tif (FrameInAnimation != 0) {', '\tif (FrameInAnimation != 0 && ExtendedTick(FrEffects)) {', (1,))


def weather(name, s):
    two = (2,)
    # Lightning rolls its chances and measures its duration in 30 FPS frames.
    s = edit(name, s, '\t\tif (LightningBurst) {', '\t\tif (!ExtendedTick(FrEffects)) {\n\t\t}\n\t\telse if (LightningBurst) {', two)
    s = edit(name, s, 'LightningDuration = Min(CTimer::GetFrameCounter() - LightningStart, 20);',
             'LightningDuration = Min(ExtendedTickCounter(FrEffects) - LightningStart, 20);', two)
    s = edit(name, s, 'LightningStart = CTimer::GetFrameCounter();', 'LightningStart = ExtendedTickCounter(FrEffects);', two)
    # Raindrops, splashes and the drifting rain angle are added per 30 FPS frame.
    s = edit(name, s, '\tif (Rain <= 0.1f)\n\t\treturn;', '\tif (Rain <= 0.1f || !ExtendedTick(FrEffects))\n\t\treturn;', (1,))
    return edit(name, s, '\t\telse if ((CGeneral::GetRandomNumber() & 0xF00) == 0){',
                '\t\telse if (ExtendedTick(FrEffects) && (CGeneral::GetRandomNumber() & 0xF00) == 0){', two)


def particle(name, s):
    two = (2,)
    # Continuous smoke, dust and spray emitters run once per 30 FPS frame, and the
    # original every-other-frame halving follows 30 FPS frames.
    # The normal build uses PS2 particles, so PC_PARTICLE is not defined. The
    # emission clock must apply outside that optional PC-only halving filter.
    marker='#ifdef PC_PARTICLE\n\tif ( ( type == PARTICLE_ENGINE_SMOKE'
    s = edit(name,s,marker,'''\tif (!ExtendedTick(FrEffects) && (type == PARTICLE_ENGINE_SMOKE
        || type == PARTICLE_ENGINE_SMOKE2 || type == PARTICLE_ENGINE_STEAM
        || type == PARTICLE_CARFLAME_SMOKE || type == PARTICLE_RUBBER_SMOKE
        || type == PARTICLE_BURNINGRUBBER_SMOKE || type == PARTICLE_EXHAUST_FUMES
        || type == PARTICLE_CARCOLLISION_DUST || type == PARTICLE_WHEEL_DIRT
        || type == PARTICLE_WHEEL_WATER || type == PARTICLE_BOAT_THRUSTJET
        || type == PARTICLE_BOAT_WAKE || type == PARTICLE_HELI_DUST)) return nil;
'''+marker,two)
    s = edit(name,s,'\t\t&& nParticleCreationInterval & CTimer::GetFrameCounter() )',
             '\t\t&& nParticleCreationInterval & ExtendedTickCounter(FrEffects) )',two)
    # Growth is per 30 FPS frame; fades, spin and animation count 30 FPS frames.
    s = edit(name, s, '\t\t\tfloat size = particle->m_fSize + particle->m_fExpansionRate;',
             '\t\t\tfloat size = particle->m_fSize + particle->m_fExpansionRate * ExtendedFrames(FrEffects);', two)
    for check in ('psystem->m_nFadeToBlackAmount != 0', 'psystem->m_nFadeAlphaAmount != 0',
                  'psystem->m_nZRotationAngleChangeAmount != 0', 'psystem->m_fZRadiusChangeAmount != 0.0f',
                  'psystem->m_nAnimationSpeed != 0', 'particle->m_nRotationStep != 0'):
        s = edit(name, s, f'\t\t\tif ( {check} )', f'\t\t\tif ( {check} && ExtendedTick(FrEffects) )', two)
    return s


def particle_object(name, s):
    # Fires, fountains, steam vents and gun flashes emit per 30 FPS frame.
    return edit(name, s, '\tif ( ++this->m_nFrameCounter >= this->m_nSkipFrames )',
                '\tif ( ExtendedTick(FrEffects) && ++this->m_nFrameCounter >= this->m_nSkipFrames )', (1,))


def rubbish(name, s):
    # Wind stirs up a sheet of paper on a schedule of 30 FPS frames.
    return edit(name, s, '\tif((CTimer::GetFrameCounter() & freq) == 0){',
                '\tif(ExtendedTick(FrEffects) && (ExtendedTickCounter(FrEffects) & freq) == 0){', (1,))


def fluff(name, s):
    # Scrolling LED message boards advance one column step per 30 FPS frame.
    return edit(name, s, '\t\tif (aScrollBars[i].IsVisible() || (CTimer::GetFrameCounter() + i) % 8 == 0)',
                '\t\tif (ExtendedTick(FrEffects) && (aScrollBars[i].IsVisible() || (ExtendedTickCounter(FrEffects) + i) % 8 == 0))', (1,))


def screen_droplets(name, s):
    # Camera-motion thresholds, spray rates and splash durations are per 30 FPS frame.
    return edit(name, s, '\tProcessCameraMovement();\n\tSprayDrops();\n\tProcessMoving();\n\tFade();',
                '\tif (ExtendedTick(FrEffects)) {\n\t\tProcessCameraMovement();\n\t\tSprayDrops();\n\t\tProcessMoving();\n\t}\n\tFade();', (1,))


def phones(name, s):
    # A ringing payphone shakes with a new offset per 30 FPS frame.
    return edit(name, s, 'm_aPhones[phoneId].m_pEntity->GetUp().z = (CGeneral::GetRandomNumber() % 1024) / 16000.0f + 1.0f;',
                'if (ExtendedTick(FrEffects)) m_aPhones[phoneId].m_pEntity->GetUp().z = (CGeneral::GetRandomNumber() % 1024) / 16000.0f + 1.0f;', (2,))


def cam(name, s):
    frames = '(UseMouse ? 1.0f : ExtendedFrames(FrCamera))'
    # Controller look adds a stick-proportional angle each frame in the extended
    # control scheme; scale it to 30 FPS frames. Mouse movement is already a delta.
    s = edit(name, s, '\tBetaOffset = LookLeftRight * TheCamera.m_fMouseAccelHorzntl * FOV / 80.0f;\n'
             '\tAlphaOffset = LookUpDown * TheCamera.m_fMouseAccelVertical * FOV / 80.0f;',
             f'\tBetaOffset = LookLeftRight * TheCamera.m_fMouseAccelHorzntl * FOV / 80.0f * {frames};\n'
             f'\tAlphaOffset = LookUpDown * TheCamera.m_fMouseAccelVertical * FOV / 80.0f * {frames};', (3,))
    s = edit(name, s, '\tBetaOffset = LookLeftRight * TheCamera.m_fMouseAccelHorzntl * FOV / 80.0f;\n'
             '\tAlphaOffset = LookUpDown * TheCamera.m_fMouseAccelVertical * FOV/80.0f;',
             f'\tBetaOffset = LookLeftRight * TheCamera.m_fMouseAccelHorzntl * FOV / 80.0f * {frames};\n'
             f'\tAlphaOffset = LookUpDown * TheCamera.m_fMouseAccelVertical * FOV/80.0f * {frames};', (1,))
    s = edit(name, s, '\tBeta += TheCamera.m_fMouseAccelHorzntl * LookLeftRight * FOV / 80.0f;\n'
             '\tAlpha += TheCamera.m_fMouseAccelVertical * LookUpDown * FOV / 80.0f;',
             f'\tBeta += TheCamera.m_fMouseAccelHorzntl * LookLeftRight * FOV / 80.0f * {frames};\n'
             f'\tAlpha += TheCamera.m_fMouseAccelVertical * LookUpDown * FOV / 80.0f * {frames};', (3,))
    # Fades re-centre the pitch by 0.05 rad per 30 FPS frame.
    s = edit(name, s, '\t\t\tAlphaOffset = 0.05f;', '\t\t\tAlphaOffset = 0.05f*ExtendedFrames(FrCamera);', (7,))
    s = edit(name, s, '\t\t\tAlphaOffset = -0.05f;', '\t\t\tAlphaOffset = -0.05f*ExtendedFrames(FrCamera);', (7,))
    # Vehicle speed feeds the camera through a per-frame exponential average.
    s = edit(name, s, '\t\tSpeedVar = 0.895f*SpeedVar + 0.105*TargetSpeedVar;',
             '\t\tif(ExtendedFrameRate(FrCamera))\n'
             '\t\t\tSpeedVar = ExtendedDecay(FrCamera, 0.895f)*SpeedVar + (1.0f - ExtendedDecay(FrCamera, 0.895f))*TargetSpeedVar;\n'
             '\t\telse\n\t\t\tSpeedVar = 0.895f*SpeedVar + 0.105*TargetSpeedVar;', (8,))
    # Mode transitions continue the previous camera's motion over one 30 FPS frame.
    return edit(name, s, '\tMakeAngleLessThan180(m_fAlphaSpeedOverOneFrame);\n',
                '\tMakeAngleLessThan180(m_fAlphaSpeedOverOneFrame);\n'
                '\tif(ExtendedFrameRate(FrCamera) && ExtendedFrames(FrCamera) > 0.0f){\n'
                '\t\tfloat perFrame = 1.0f/ExtendedFrames(FrCamera);\n'
                '\t\tm_cvecSourceSpeedOverOneFrame *= perFrame;\n'
                '\t\tm_cvecTargetSpeedOverOneFrame *= perFrame;\n'
                '\t\tm_cvecUpOverOneFrame *= perFrame;\n'
                '\t\tm_fFovSpeedOverOneFrame *= perFrame;\n'
                '\t\tm_fBetaSpeedOverOneFrame *= perFrame;\n'
                '\t\tm_fAlphaSpeedOverOneFrame *= perFrame;\n'
                '\t}\n', (1,))


def camera(name, s):
    # Average camera speed is distance per 30 FPS frame; it silences chatter when fast.
    return edit(name, s, '\tm_CameraSpeedSoFar += (GetPosition() - m_PreviousCameraPosition).Magnitude();',
                '\tm_CameraSpeedSoFar += (GetPosition() - m_PreviousCameraPosition).Magnitude() / Max(ExtendedFrames(FrCamera), 0.01f);', (2,))


def hud(name, s):
    sixteen = (16,)
    # Timer and counter flash for fifty 30 FPS frames; the pager slides out per 30 FPS frame.
    s = edit(name, s, '\t\t\t\t\tif (++TimerFlashTimer > 50)', '\t\t\t\t\tif (ExtendedTick(FrInterface) && ++TimerFlashTimer > 50)', sixteen)
    s = edit(name, s, '\t\t\t\t\tif (++CounterFlashTimer > 50)', '\t\t\t\t\tif (ExtendedTick(FrInterface) && ++CounterFlashTimer > 50)', sixteen)
    return edit(name, s, '\t\t\t\tPagerXOffset += fStep;', '\t\t\t\tPagerXOffset += fStep * ExtendedFrames(FrInterface);', sixteen)


def darkel(name, s):
    # The last four seconds of a rampage timer blink on alternate 30 FPS frames.
    return edit(name, s, 'if (timeLeft > 4000 || CTimer::GetFrameCounter() & 1) {',
                'if (timeLeft > 4000 || ExtendedTickCounter(FrInterface) & 1) {', (1,))


def audio_logic(name, s):
    # Engine sample blending and pitch ramps are per 30 FPS frame. Acceleration is
    # the speed change over one 30 FPS frame.
    s = edit(name, s, 'automobile->m_fGasPedalAudio *= 0.4f;', 'automobile->m_fGasPedalAudio *= ExtendedDecay(FrAudio, 0.4f);', (4,))
    s = edit(name, s, 'automobile->m_fGasPedalAudio *= 0.6f;', 'automobile->m_fGasPedalAudio *= ExtendedDecay(FrAudio, 0.6f);', (4,))
    s = edit(name, s, 'params.m_fVelocityChange + 0.001f < automobile->m_fVelocityChangeForAudio) {',
             'params.m_fVelocityChange + 0.001f*ExtendedFrames(FrAudio) < automobile->m_fVelocityChangeForAudio) {', (2,))
    s = edit(name, s, '\t\t\t\t\tif (nCruising > 3)\n\t\t\t\t\t\tnCruising--;\n\t\t\t\t} else\n\t\t\t\t\tif (nCruising < 800)\n\t\t\t\t\t\tnCruising++;',
             '\t\t\t\t\tif (nCruising > 3 && ExtendedTick(FrAudio))\n\t\t\t\t\t\tnCruising--;\n\t\t\t\t} else\n'
             '\t\t\t\t\tif (nCruising < 800 && ExtendedTick(FrAudio))\n\t\t\t\t\t\tnCruising++;', (2,))
    s = edit(name, s, 'currentGear < 2 && params.m_fVelocityChange - automobile->m_fVelocityChangeForAudio < 0.01f) {',
             'currentGear < 2 && params.m_fVelocityChange - automobile->m_fVelocityChangeForAudio < 0.01f*ExtendedFrames(FrAudio)) {', (2,))
    s = edit(name, s, '\t\t\t\tif (nAccel < 60)\n\t\t\t\t\tnAccel++;\n\t\t\t} else\n\t\t\t\tif (nAccel > 0)\n\t\t\t\t\tnAccel--;',
             '\t\t\t\tif (nAccel < 60 && ExtendedTick(FrAudio))\n\t\t\t\t\tnAccel++;\n\t\t\t} else\n'
             '\t\t\t\tif (nAccel > 0 && ExtendedTick(FrAudio))\n\t\t\t\t\tnAccel--;', (1,))
    # Mission speech and police scanner timeouts are counted in 30 FPS frames.
    s = edit(name, s, 'if (++nFramesUntilFailedLoad >= 90) {', 'if (ExtendedTick(FrAudio) && ++nFramesUntilFailedLoad >= 90) {', (1,))
    s = edit(name, s, 'if (++nFramesForPretendPlaying >= 120) {', 'if (ExtendedTick(FrAudio) && ++nFramesForPretendPlaying >= 120) {', (1,))
    s = edit(name, s, '\t\t\t\t\t\tif (nCheckPlayingDelay > 0) {\n\t\t\t\t\t\t\tnCheckPlayingDelay--;',
             '\t\t\t\t\t\tif (nCheckPlayingDelay > 0) {\n\t\t\t\t\t\t\tif (ExtendedTick(FrAudio)) nCheckPlayingDelay--;', (1,))
    s = edit(name, s, '|| m_nMissionAudioFramesToPlay-- == 0) {', '|| ExtendedTick(FrAudio) && m_nMissionAudioFramesToPlay-- == 0) {', (1,))
    return edit(name, s, 'm_aPedCommentQueue[queue][m_aPedCommentOrderList[queue][i]].m_nLoadingTimeout--;',
                'if (ExtendedTick(FrAudio)) m_aPedCommentQueue[queue][m_aPedCommentOrderList[queue][i]].m_nLoadingTimeout--;', (1,))


def music_manager(name, s):
    two = (2,)
    # The radio retunes after thirty 30 FPS frames; music fades back in over forty.
    s = edit(name, s, '\t\tif (gRetuneCounter != 0) {\n\t\t\tif (gRetuneCounter > 1) gRetuneCounter--;',
             '\t\tif (gRetuneCounter != 0 && ExtendedTick(FrAudio)) {\n\t\t\tif (gRetuneCounter > 1) gRetuneCounter--;', two)
    s = edit(name, s, '\t\tif (gNumRetunePresses) {\n\t\t\tif (gRetuneCounter != 0) gRetuneCounter--;',
             '\t\tif (gNumRetunePresses && ExtendedTick(FrAudio)) {\n\t\t\tif (gRetuneCounter != 0) gRetuneCounter--;', two)
    s = edit(name, s, '\t\t\t\t} else if (nFramesSinceCutsceneEnded < 20) {\n\t\t\t\t\tnFramesSinceCutsceneEnded++;',
             '\t\t\t\t} else if (nFramesSinceCutsceneEnded < 20) {\n\t\t\t\t\tif (ExtendedTick(FrAudio)) nFramesSinceCutsceneEnded++;', two)
    return edit(name, s, '\t\t\t\t\tvolume = 3 * (nFramesSinceCutsceneEnded - 20) + 25;\n\t\t\t\t\tnFramesSinceCutsceneEnded++;',
                '\t\t\t\t\tvolume = 3 * (nFramesSinceCutsceneEnded - 20) + 25;\n\t\t\t\t\tif (ExtendedTick(FrAudio)) nFramesSinceCutsceneEnded++;', two)


def frontend(name, s):
    one = (1,)
    # Held keys and sticks pan and zoom the paused map per 30 FPS frame of real time.
    # Mouse dragging and wheel steps are already discrete.
    s = edit(name, s, '#define ZOOM(x, y, in) \\', 'static float extendedMapZoomFrames = 1.0f;\n#define ZOOM(x, y, in) \\', one)
    s = edit(name, s, '\t\tfloat z2 = in? 1.1f : 1.f/1.1f; \\', '\t\tfloat z2 = Pow(in? 1.1f : 1.f/1.1f, extendedMapZoomFrames); \\', one)
    for direction in ('false', 'true'):
        s = edit(name, s, f'\t\telse\n\t\t\tZOOM(SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2, {direction});',
                 f'\t\telse {{\n\t\t\textendedMapZoomFrames = ExtendedRealFrames(FrInterface);\n'
                 f'\t\t\tZOOM(SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2, {direction});\n\t\t\textendedMapZoomFrames = 1.0f;\n\t\t}}', one)
    for before in ('fMapCenterX += 15.0f;', 'fMapCenterX -= 15.0f;', 'fMapCenterY += 15.0f;', 'fMapCenterY -= 15.0f;',
                   'fMapCenterX -= CPad::GetPad(0)->GetLeftStickX() / 128.0f * 20.0f;',
                   'fMapCenterY -= CPad::GetPad(0)->GetLeftStickY() / 128.0f * 20.0f;'):
        s = edit(name, s, f'\t\t{before}', f'\t\t{before[:-1]} * ExtendedRealFrames(FrInterface);', one)
    return s


def photo_mode(name, s):
    one = (1,)
    # Held adjustment keys change values per 30 FPS frame.
    for before, after in (('cameraFOV--;', 'cameraFOV -= ExtendedFrames(FrInterface);'),
                          ('cameraFOV++;', 'cameraFOV += ExtendedFrames(FrInterface);'),
                          ('cameraTilt -= 0.02f;;', 'cameraTilt -= 0.02f*ExtendedFrames(FrInterface);'),
                          ('cameraTilt += 0.02f;', 'cameraTilt += 0.02f*ExtendedFrames(FrInterface);'),
                          ('rotateAngle -= 0.05f;', 'rotateAngle -= 0.05f*ExtendedFrames(FrInterface);'),
                          ('rotateAngle += 0.05f;', 'rotateAngle += 0.05f*ExtendedFrames(FrInterface);'),
                          ('sunAndMoonAngle += 0.02f;', 'sunAndMoonAngle += 0.02f*ExtendedFrames(FrInterface);'),
                          ('sunAndMoonAngle -= 0.02f;', 'sunAndMoonAngle -= 0.02f*ExtendedFrames(FrInterface);')):
        s = edit(name, s, f'\t\t\t\t{before}', f'\t\t\t\t{after}', one)
    s = edit(name, s, '\t\t\t\t\t\tanimFrame -= 0.01;', '\t\t\t\t\t\tanimFrame -= 0.01*ExtendedFrames(FrInterface);', one)
    s = edit(name, s, '\t\t\t\t\t\tanimFrame += 0.01;', '\t\t\t\t\t\tanimFrame += 0.01*ExtendedFrames(FrInterface);', one)
    # Keyboard flight accelerates per 30 FPS frame, so its per-frame movement is
    # scaled too. The pad sets a speed per 30 FPS frame directly.
    s = edit(name, s, '\t\t\tPanSpeedY = -pad->NewState.LeftShoulder2 / 255.0f * 0.25f + pad->NewState.RightShoulder2 / 255.0f * 0.25f;',
             '\t\t\tPanSpeedY = (-pad->NewState.LeftShoulder2 / 255.0f * 0.25f + pad->NewState.RightShoulder2 / 255.0f * 0.25f) * ExtendedFrames(FrInterface);', one)
    return edit(name, s, '\tCVector source = cameraPos + forward * Speed + up * PanSpeedY + right * PanSpeedX;',
                '\tCVector source = cameraPos + (forward * Speed + up * PanSpeedY + right * PanSpeedX) * (pad->IsAffectedByController ? 1.0f : ExtendedFrames(FrInterface));', one)


PATCHES = {
    'Timer.cpp': timer,
    'Physical.cpp': physical,
    'Automobile.cpp': automobile,
    'Boat.cpp': boat,
    'Door.cpp': door,
    'Heli.cpp': heli,
    'Plane.cpp': plane,
    'PlayerInfo.cpp': player_info,
    'Pad.cpp': pad,
    'CarAI.cpp': car_ai,
    'CarCtrl.cpp': car_ctrl,
    'Population.cpp': population,
    'Object.cpp': object_,
    'Ped.cpp': ped,
    'PlayerPed.cpp': player_ped,
    'WaterCannon.cpp': water_cannon,
    'Explosion.cpp': explosion,
    'ProjectileInfo.cpp': projectile_info,
    'SpecialFX.cpp': special_fx,
    'Weather.cpp': weather,
    'Particle.cpp': particle,
    'ParticleObject.cpp': particle_object,
    'Rubbish.cpp': rubbish,
    'Fluff.cpp': fluff,
    'screendroplets.cpp': screen_droplets,
    'Phones.cpp': phones,
    'Cam.cpp': cam,
    'Camera.cpp': camera,
    'Hud.cpp': hud,
    'Darkel.cpp': darkel,
    'AudioLogic.cpp': audio_logic,
    'MusicManager.cpp': music_manager,
    'Frontend.cpp': frontend,
    'PhotoMode.cpp': photo_mode,
}


def verify_frame_rate_patches():
    missing = sorted(set(PATCHES) - patched)
    if missing:
        raise ValueError('Frame-rate source files were not patched: ' + ', '.join(missing))
