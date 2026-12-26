"""Connect sustained flame sources after merging the two re3 branches."""
from .prepare_re3 import replace_once


def patch(engine):
    def edit(path, before, after):
        target = engine/path
        source = target.read_text(encoding='latin1')
        target.write_bytes(replace_once(source, before, after).encode('latin1'))

    # Share the vehicle attachment calculation between the continuous light
    # and the slower emission tick. Leave the smoke timer and RNG inside it.
    path = 'src/core/Fire.cpp'
    source = (engine/path).read_text(encoding='latin1')
    start = source.index('\tif (ExtendedTick(FrEffects) && CTimer::GetTimeInMilliseconds() > m_nNextTimeToAddFlames)')
    pos = source.index('\t\tfirePos = m_vecPos;', start)
    end = source.index('\t\tCParticle::AddParticle(PARTICLE_CARFLAME, firePos,', pos)
    attachment = ''.join(line[1:] if line.startswith('\t') else line
                         for line in source[pos:end].splitlines(True))
    edit(path, source[start:end], attachment + source[start:pos])
    anchor = 'firePos.z = ModelInfo.z + 0.15f;\n\t}'
    edit(path, anchor, anchor + """
    const auto outlet = Re3PixelEngineOutlet(veh && veh->IsVehicle() ? veh : nullptr,firePos);
    firePos = outlet.exit;""")
    # The unparented non-script overload is the native Molotov ground fire.
    anchor = 'CParticle::AddParticle(PARTICLE_CARFLAME, firePos,'
    edit(path, anchor, 'auto* flame = ' + anchor)
    anchor = '0, m_fStrength, 0, 0, 0, 0);'
    edit(path, anchor, anchor + '''
        if (Re3PixelFireParticle(flame, veh && veh->IsVehicle(), !m_pEntity && !m_bIsScriptFire,outlet.guided))
            flame->m_vecPrevPosition = flame->m_vecPosition;
        if (flame && outlet.panel) flame->m_fSize *= outlet.aperture;''')
    guard = 'if(!Gta2kReferenceFireLight(m_vecPos,m_fStrength,nRandNumber/127.f))'
    edit(path, guard, '\t\tif (!Re3PixelFireLight(outlet.light, m_fStrength*(.55f+.45f*outlet.aperture), this) &&\n'
         '\t\t    !Gta2kReferenceFireLight(m_vecPos,m_fStrength,nRandNumber/127.f))')

    path = 'src/vehicles/Automobile.cpp'
    anchor = '// Car is on fire\n\n\t\tif(ExtendedTick(FrEffects)){'
    edit(path, anchor, """// Car is on fire
        const auto outlet = Re3PixelEngineOutlet(this,damagePos);
        damagePos = outlet.exit;
        if(ExtendedTick(FrEffects)){""")
    # Keep the original damage status and steam/smoke cadence.
    anchor = 'if(engineStatus < ENGINE_STATUS_STEAM2){'
    edit(path, anchor, """const auto outlet = Re3PixelEngineOutlet(this,damagePos,false);
    damagePos = outlet.exit;
    if(outlet.panel)direction.z += .068f;
    """ + anchor)
    # If CFire is already attached it owns the light, including on vehicles.
    edit('src/vehicles/Automobile.cpp', 'Re3FireVehicleLight(damagePos);',
         'if (m_pCarFire || !Re3PixelFireLight(outlet.light, .48f+.42f*outlet.aperture, this))\n'
         '\t\t\tRe3FireVehicleLight(damagePos);')
    # Damage flames emit at 30 Hz, three times the CFire cadence. Reduce
    # the additive overlap without changing emission, removal or RNG.
    for path, origin in (('src/vehicles/Automobile.cpp', 'damagePos'),
                         ('src/vehicles/Boat.cpp', 'smokePos')):
        anchor = 'CParticle::AddParticle(PARTICLE_CARFLAME, ' + origin + ','
        source = (engine/path).read_text(encoding='latin1')
        start = source.index(anchor)
        call = source[start:source.index(';', start)+1]
        edit(path, call, 'const bool pixelFlame = Re3PixelUsesSurface() && !Gta2kReferenceFireProfile(PARTICLE_CARFLAME);\n'
             '\t\t\tauto* flame = ' + call + '''
            if (flame && pixelFlame) {
                Re3PixelFireParticle(flame, true, false);
                flame->m_fSize *= .76f;
                flame->m_nColorIntensity = flame->m_nColorIntensity * 3 / 5;
                flame->m_vecVelocity += GetRight() * (.048f * Sin(CTimer::GetTimeInMilliseconds() * .039f));
            }''')
    edit('src/vehicles/Automobile.cpp', 'Re3PixelFireParticle(flame, true, false);',
         'Re3PixelFireParticle(flame, true, false, outlet.guided);')
    # Preserve the three native random draws. Feed the puff from the hot
    # outlet instead of a point randomly selected up to 2.25 m above it.
    edit('src/vehicles/Automobile.cpp', 'CParticle::AddParticle(PARTICLE_CARFLAME_SMOKE, coors,',
         'CParticle::AddParticle(PARTICLE_CARFLAME_SMOKE, outlet.guided ? damagePos : coors,')
    edit('src/vehicles/Automobile.cpp', 'flame->m_fSize *= .76f;',
         'flame->m_fSize *= .76f * outlet.aperture;')
    # Lift the burning engine's smoke out of the hot core. Ordinary damage
    # smoke and exhaust use separate emission sites.
    edit('src/vehicles/Automobile.cpp',
         'Gta2kPrepareAlphaEngineSmoke(CParticle::AddParticle(PARTICLE_ENGINE_SMOKE2, damagePos, CVector(0.0f, 0.0f, 0.0f), nil, 0.5f));',
         '''auto* smoke = CParticle::AddParticle(PARTICLE_ENGINE_SMOKE2,
            damagePos + CVector(0,0,pixelFlame ? .1f : 0.f),
            CVector(0,0,pixelFlame ? .14f : 0.f), nil, pixelFlame ? .33f*outlet.aperture : .5f);
        Gta2kPrepareAlphaEngineSmoke(smoke);
        if (pixelFlame && smoke) smoke->m_nAlpha /= 2;''')
    for path in ('src/vehicles/Boat.cpp', 'src/objects/ParticleObject.cpp'):
        (engine/path).write_bytes(b'#include "FireHost.h"\n#include "PixelHost.h"\n' + (engine/path).read_bytes())
    anchor = '\t\tif(m_fHealth < 150.0f){'
    edit('src/vehicles/Boat.cpp', anchor, anchor +
         '\n\t\t\tif (!m_pCarFire) Re3PixelFireLight(smokePos, .9f, this);')
    # Zero chooses the native FLAME preset on scripted wrecks. Give the
    # light a matching default without altering script data or emission.
    anchor = '\tif ( ExtendedTick(FrEffects) && ++this->m_nFrameCounter >= this->m_nSkipFrames )'
    edit('src/objects/ParticleObject.cpp', anchor,
         '\tif (m_Type == POBJECT_SMALL_FIRE || m_Type == POBJECT_BIG_FIRE)\n'
         '\t\tRe3PixelFireLight(GetPosition(), m_fSize == 0.f ? (m_Type == POBJECT_BIG_FIRE ? 1.25f : .9f) : m_fSize, this);\n\n' + anchor)

    path = 'src/weapons/Explosion.cpp'
    anchor = 'if (explosion.m_ExplosionType!=EXPLOSION_MOLOTOV && BetaPress::Blast())'
    edit(path, anchor, '''const bool pixelBlast = Re3PixelBlast(explosion.m_vecPosition, explosion.m_ExplosionType, someTime);
            if (!pixelBlast && explosion.m_ExplosionType!=EXPLOSION_MOLOTOV && BetaPress::Blast())''')
    # Replace the alternating native flash only, retaining the scorch mark,
    # animated burst textures, timing, water rejection and gameplay effects.
    anchor = 'if(!Gta2kReferenceExplosionLightEnabled()){\nif (ExtendedTickCounter(FrEffects) & 1)'
    source = (engine/path).read_text(encoding='latin1')
    if source.count(anchor) != 2:
        raise ValueError('Expected native blast and vehicle flash paths')
    (engine/path).write_bytes(source.replace(anchor, anchor.replace('if(!Gta2k', 'if(!pixelBlast && !Gta2k')).encode('latin1'))

    path = 'src/renderer/Particle.cpp'
    anchor = 'particle->m_vecPosition = moveStep;'
    edit(path, anchor, '''if ((i==PARTICLE_FLAME || i==PARTICLE_CARFLAME || i==PARTICLE_FIREBALL) &&
                Re3PixelUsesSurface() && !Gta2kReferenceFireProfile(psystem->m_Type))
                Re3PixelSlideFlame(*particle,moveStep);
            ''' + anchor)
    anchor = 'CSprite::InitSpriteBuffer2D();'
    edit(path, anchor, anchor + '\n\tconst bool smokeClouds = Re3PixelDrawClouds();\n\tif (!smokeClouds) Re3PixelDrawGas();')
    anchor = 'const auto& system=mod_ParticleSystemManager.m_aParticles[type];'
    edit(path, anchor, anchor + '\n        if (smokeClouds && Re3PixelSmokeType(type)) continue;\n        if (type == PARTICLE_FIREBALL && Re3PixelDeferJet()) continue;')
    anchor = '\t\t\t\t\t\tif ( particle->m_nRotation != 0 )'
    edit(path, anchor, '''                        if ((i == PARTICLE_FLAME || i == PARTICLE_CARFLAME) &&
                            !previousReferenceSolid && !(flags & (DRAW_OPAQUE | DRAW_DARK)) &&
                            frames && prevFrame && Re3PixelUsesSurface() && !Gta2kReferenceFireProfile(psystem->m_Type))
                            Re3PixelDrawFlame(*particle, psystem->m_nLifeSpan, coors, w, h);
                        else if ( particle->m_nRotation != 0 )''')

    # The weather pass reads opaque depth. A jet in front of distant sky
    # would inherit the sky's fog at the silhouette of a nearby wall.
    main = engine/'src/core/main.cpp'
    source = main.read_text(encoding='latin1')
    if source.count('Re3PixelRender();') != 2:
        raise ValueError('Expected both main camera paths')
    source = source.replace('Re3PixelRender();', 'Re3PixelRender(); Re3PixelRenderJet();')
    main.write_bytes(b'#include "FireHost.h"\n' + source.encode('latin1'))
