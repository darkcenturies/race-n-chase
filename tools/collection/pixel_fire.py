"""Connect sustained flame sources after merging the two re3 branches."""
from hashlib import sha256
from pathlib import Path
import struct
from .prepare_re3 import replace_once


def haze(engine):
    # Only the owned Alpha Edition pack supplies the Luigi's alley sprite.
    # Convert its D3D8 ARGB4444 pointlight locally, without overriding map fog.
    root = Path(__file__).resolve().parents[2]
    link = root / 'mods/open_beta/.harbor-effects'
    source = root / 'game/modloader/gta-2k-alpha-edition/effects.txd'
    if link.is_file():
        source = Path(link.read_text(encoding='utf-8'))
    elif not source.is_file():
        return
    txd = source.read_bytes()
    if sha256(txd).hexdigest() != '6c6725dd8931a948b563f71ab38843a4c7b10af327cb0f296759bfe5e34e96a2':
        raise ValueError(f'Expected the approved Alpha Edition effects dictionary at {source}')
    if txd[60:71] != b'pointlight\0' or struct.unpack_from('<IIHH', txd, 124) != (0x300, 1, 32, 32):
        raise ValueError('Invalid pointlight texture')
    pixels = struct.unpack_from('<1024H', txd, 144)
    rgba = [(v >> shift & 15)*17 for v in pixels for shift in (8, 4, 0, 12)]
    (engine/'src/extras/PixelHaze.inc').write_text(
        ''.join(','.join(map(str, rgba[i:i+64])) + ',\n' for i in range(0, len(rgba), 64)), encoding='ascii')


def patch_storm(engine):
    from tools.source_val_pixel import one
    files = {}
    for key in ("src/renderer/Weather.cpp","src/audio/sampman_oal.cpp"):
        files[key] = (engine / key).read_bytes().replace(b'\r\n', b'\n')
    api = Path(__file__).resolve().parents[2] / "src/mod_api"
    for name in ("PixelStorm.h", "PixelThunder.inc"):
        files["src/extras/" + name] = (api / name).read_bytes()
    name = "src/renderer/Weather.cpp"
    text = files[name].decode("latin1")
    text = one(text, "\t// Lightning\n", "\t// Lightning\n" + """    if(Re3PixelStormEnabled()){
        LightningBurst=LightningFlash=false;
        WhenToPlayLightningSound=0;
        const auto& eye=TheCamera.GetPosition();
        const auto& dir=TheCamera.GetForward();
        auto& event=pixel_storm::storm;
        if(event.advance(CTimer::GetTimeInMilliseconds(),Rain>.19f && (NewWeatherType==WEATHER_RAINY || OldWeatherType==WEATHER_RAINY),
                         eye.x,eye.y,eye.z,dir.x,dir.y)){
            bool found=false;
            const float ground=CWorld::FindGroundZFor3DCoord(event.x,event.y,600.f,&found);
            if(found)event.z=ground;
        }
        if(event.pending)event.locate(eye.x,eye.y,eye.z,dir.x,dir.y);
        if(event.thunder()){
#ifdef AUDIO_OAL
            extern bool Re3PlayThunder(bool);
            if(!Re3PlayThunder(TheCamera.SoundDistUp<20.f))
#endif
                DMAudio.PlayOneShot(SoundHandle,SOUND_LIGHTNING,4.f+18.f*event.nearby);
        }
    }else{
        pixel_storm::storm={};
""")
    text = one(text, "\t// Wet roads\n", "    }\n\t// Wet roads\n")
    files[name] = ('#include "PixelStorm.h"\nextern bool Re3PixelStormEnabled();\n' + text).encode("latin1")
    name = "src/audio/sampman_oal.cpp"
    text = files[name].decode("latin1")
    text = one(text, "ALCcontext   *ALContext = NULL;", 'ALCcontext   *ALContext = NULL;\n#include "PixelThunder.inc"')
    text = one(text, "\t\talcMakeContextCurrent(NULL);", "\t\tReleaseThunder();\n\t\talcMakeContextCurrent(NULL);")
    entry = "cSampleManager::Service(void)\n{"
    text = one(text, entry, entry + "\n\tServiceThunder(m_nEffectsVolume,m_nEffectsFadeVolume);")
    files[name] = ('#include "PixelStorm.h"\n' + text).encode("latin1")

    for name, data in files.items():
        (engine / name).write_bytes(data)


def thunder(engine, cache):
    # Fission9, Thunderclap and Distant Thunder 4 (CC0). See config/dependencies.json.
    from tools.fetch import fetch
    with (engine / "src/extras/ThunderClips.inc").open("w", encoding="ascii", newline="\n") as out:
        for clip in ("thunder534023", "thunder581125"):
            data = fetch(clip, cache / (clip + ".mp3")).read_bytes()
            print("static const unsigned char " + clip + "[] = {", file=out)
            for i in range(0, len(data), 32):
                print(",".join(map(str, data[i:i+32])) + ",", file=out)
            print("};", file=out)


def patch(engine, cache):
    thunder(engine, cache)
    patch_storm(engine)
    haze(engine)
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
    edit(path, 'CParticle::AddParticle(PARTICLE_CARFLAME_SMOKE, firePos,',
         'CParticle::AddParticle(PARTICLE_CARFLAME_SMOKE, outlet.smoke,')
    # The unparented non-script overload is the native Molotov ground fire.
    anchor = 'CParticle::AddParticle(PARTICLE_CARFLAME, firePos,'
    edit(path, anchor, 'auto* flame = ' + anchor)
    anchor = '0, m_fStrength, 0, 0, 0, 0);'
    edit(path, anchor, anchor + '''
        if (Re3PixelFireParticle(flame, m_pEntity && m_pEntity->IsVehicle(), !m_pEntity && !m_bIsScriptFire,
                                 outlet.guided, m_pEntity && m_pEntity->IsPed()))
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
    # Bullets can skip every native steam stage. Keep the original
    # damage byte and native particle cadence intact.
    edit(path, 'if(engineStatus < ENGINE_STATUS_STEAM1)\n\t\treturn;', """if(engineStatus < ENGINE_STATUS_STEAM1){
        Re3PixelDamageVapour(*this);
        return;
    }""")
    anchor = 'if(engineStatus < ENGINE_STATUS_STEAM2){'
    edit(path, anchor, """const auto outlet = Re3PixelEngineOutlet(this,damagePos,false);
    damagePos = outlet.smoke;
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
        edit(path, call, 'const bool pixelFlame = Re3PixelDeferFlame(PARTICLE_CARFLAME);\n'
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
         'CParticle::AddParticle(PARTICLE_CARFLAME_SMOKE, outlet.guided ? outlet.smoke : coors,')
    edit('src/vehicles/Automobile.cpp', 'flame->m_fSize *= .76f;',
         'flame->m_fSize *= .76f * outlet.aperture;')
    # Lift the burning engine's smoke out of the hot core. Ordinary damage
    # smoke and exhaust use separate emission sites.
    edit('src/vehicles/Automobile.cpp',
         'Gta2kPrepareAlphaEngineSmoke(CParticle::AddParticle(PARTICLE_ENGINE_SMOKE2, damagePos, CVector(0.0f, 0.0f, 0.0f), nil, 0.5f));',
         '''auto* smoke = CParticle::AddParticle(PARTICLE_ENGINE_SMOKE2,
            outlet.smoke + CVector(0,0,pixelFlame ? .1f : 0.f),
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
                Re3PixelDeferFlame(i))
                Re3PixelSlideFlame(*particle,moveStep);
            ''' + anchor)
    # Keep animation bounds owned by the renderer, including replacement rasters.
    anchor = 'void CParticle::ReloadConfig()'
    edit(path, anchor, 'int Re3PixelRasterCount(RwRaster** frames){return Gta2kParticleRasterCount(frames);}\n' + anchor)
    anchor = 'CSprite::InitSpriteBuffer2D();'
    edit(path, anchor, anchor + '\n\tconst bool smokeClouds = Re3PixelDrawClouds();\n\tif (!smokeClouds) Re3PixelDrawGas();')
    anchor = 'const auto& system=mod_ParticleSystemManager.m_aParticles[type];'
    edit(path, anchor, anchor + '\n        if (system.m_pParticles && Re3PixelParticleKind(type)==5) continue;\n        if (smokeClouds && Re3PixelSmokeType(type)) continue;\n        if (Re3PixelDeferFlame(type)) continue;')

    # Draw all active flame rasters after weather. The scene depth buffer
    # still clips the fire, but sky fog cannot cut the top off its plume.
    main = engine/'src/core/main.cpp'
    source = main.read_text(encoding='latin1')
    if source.count('Re3PixelRender();') != 2:
        raise ValueError('Expected both main camera paths')
    source = source.replace('Re3PixelRender();', 'Re3PixelRender(); Re3PixelRenderFlames();')
    main.write_bytes(b'#include "FireHost.h"\n' + source.encode('latin1'))
    engine_smoke(engine)
    local_clouds(engine)


def engine_smoke(engine):
    """Mark only guided vehicle smoke. Preserve native particles for fallback."""
    import re
    for name in ('src/core/Fire.cpp', 'src/vehicles/Automobile.cpp'):
        target = engine/name
        source = target.read_text(encoding='latin1')
        source, count = re.subn(
            r'CParticle::AddParticle\(PARTICLE_CARFLAME_SMOKE, outlet\.[^;]+?\)(?=;)',
            r'Re3PixelEngineSmoke(\g<0>,outlet)', source)
        if count != 1:
            raise ValueError(f'Unexpected burning smoke sites in {name}')
        if name.endswith('Automobile.cpp'):
            anchor = 'const auto outlet = Re3PixelEngineOutlet(this,damagePos,false);'
            # Damage smoke and native sprites share a mount but not a speed limit.
            # The ignition path already supplies its own burning outlet.
            source = replace_once(source, anchor, """if(engineStatus >= ENGINE_STATUS_ON_FIRE && m_fHealth <= 250.f)
        return;
    if(fwdSpeed >= 90.f){
        if((GetPosition()-TheCamera.GetPosition()).MagnitudeSqr() <= 90.f*90.f && Re3PixelUsesSurface())
            Re3PixelEngineOutlet(this,damagePos,false);
        return;
    }
    """ + anchor)
            source = replace_once(source, 'Gta2kPrepareAlphaEngineSmoke(smoke);',
                                  'Gta2kPrepareAlphaEngineSmoke(Re3PixelEngineSmoke(smoke,outlet));')
            source, count = re.subn(
                r'CParticle::AddParticle\(PARTICLE_ENGINE_(?:STEAM|SMOKE2?), damagePos,[^()\n;]*\)',
                r'Re3PixelEngineSmoke(\g<0>,outlet)', source)
            if count != 5:
                raise ValueError('Unexpected engine damage smoke sites')
        target.write_bytes(source.encode('latin1'))


def local_clouds(engine):
    """Feed both exhaust pipes and map-authored mist to the existing smoke pass."""
    path = engine/'src/vehicles/Automobile.cpp'
    source = path.read_text(encoding='latin1')
    # Refresh the model-space outlets when native traffic particles are
    # suppressed. Keep the original particle count and random draws intact.
    # Allow five metres for the mount offset before the exact 55 m test.
    source = replace_once(source, 'if(bEngineOn && fwdSpeed < 90.0f){', """if(bEngineOn && (fwdSpeed < 90.0f ||
           ((GetPosition()-TheCamera.GetPosition()).MagnitudeSqr() <= 60.f*60.f && Re3PixelUsesSurface()))){""")
    anchor = 'n = 4.0f*m_fGasPedal;'
    source = replace_once(source, anchor, anchor + """
            if(fwdSpeed >= 90.f || n < 0){
                if(fwdSpeed >= 90.f || Re3PixelUsesSurface()){
                    Re3PixelExhaust(nullptr,pos1,*this);
                    if(dblExhaust)Re3PixelExhaust(nullptr,pos2,*this);
                }
            }else""")
    for pipe, count in (('pos1', 2), ('pos2', 1)):
        site = f'CParticle::AddParticle(PARTICLE_EXHAUST_FUMES, {pipe}, dir)'
        if source.count(site) != count:
            raise ValueError(f'Unexpected exhaust sites for {pipe}')
        source = source.replace(site, f'Re3PixelExhaust({site},{pipe},*this)')
    path.write_bytes(source.encode('latin1'))
    path = engine/'src/renderer/PointLights.cpp'
    source = path.read_text(encoding='latin1')
    anchor = 'if(aLights[i].fogType != FOG_NORMAL && aLights[i].fogType != FOG_ALWAYS)'
    source = replace_once(source, anchor,
                          'if(aLights[i].type == LIGHT_FOGONLY_ALWAYS && Re3PixelMapMist())continue;\n\t\t' + anchor)
    path.write_bytes(b'#include "FireHost.h"\n' + source.encode('latin1'))
