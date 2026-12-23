"""Apply archived FPS fixes to the verified raw Extended source, without variants."""
import hashlib,json
from pathlib import Path
from tools import patch_frame_rate as legacy
from tools.source_fps_details import patch_fps_details
ROOT=Path(__file__).resolve().parents[1]
SITES=json.loads((ROOT/'config/source-frame-rate-sites.json').read_text())

def patch_source_frame_rate(name,source):
    if name not in legacy.PATCHES:return patch_fps_details(name,source)
    seen=set()
    def edit(filename,text,before,after,counts):
        key=hashlib.sha256(before.encode()).hexdigest()
        expected=SITES[filename][key];seen.add(key)
        if filename=='Timer.cpp':
            before=before.replace('\n break;','');after=after.replace('\n break;','')
        if text.count(before)!=expected:raise ValueError('Pinned source FPS count differs: '+filename+' '+key)
        if filename=='Timer.cpp':
            # FIX_BUGS has the actual unscaled frame duration; the historical
            # fallback branch has no dblUpdInMs local.
            parts=text.split(before)
            return parts[0]+after+parts[1]+after.replace('dblUpdInMs','CTimer::GetTimeStepNonClipped()*20.0')+parts[2]
        return text.replace(before,after)
    previous=legacy.edit;legacy.edit=edit
    try:result=legacy.PATCHES[name](name,source)
    finally:legacy.edit=previous
    if seen!=set(SITES[name]):raise ValueError('Unvisited source FPS sites: '+name)
    if name=='Ped.cpp':
        before='-0.016f * CTimer::GetTimeStep() > m_vecMoveSpeed.z'
        if result.count(before)!=2:raise ValueError('Pinned small-fall threshold differs')
        result=result.replace(before,'-0.016f * (ExtendedFrameRate(FrPedestrians) ? Max(50.0f/30.0f,CTimer::GetTimeStep()) : CTimer::GetTimeStep()) > m_vecMoveSpeed.z')
    if name=='Particle.cpp':
        # Crash dust is an impact burst; preserve it between emission ticks.
        result=result.replace('|| type == PARTICLE_CARCOLLISION_DUST || type == PARTICLE_WHEEL_DIRT','|| type == PARTICLE_WHEEL_DIRT')
        before='CVector moveStep = particle->m_vecPosition + ( particle->m_vecVelocity * CTimer::GetTimeStep() );'
        if result.count(before)!=1:raise ValueError('Pinned particle drift differs')
        result=result.replace(before,'''CVector moveStep = particle->m_vecPosition + particle->m_vecVelocity * (timedMotion?motion.positionTime:particleStep);
            const float dampedZ=particle->m_vecVelocity.z*particleDamping;
            const bool accelerate=(gravity>0 && dampedZ>-50.0f*gravity) || (gravity<0 && dampedZ<-5.0f*gravity);
            if(timedMotion && accelerate)moveStep.z-=gravity*motion.forcePositionTime;''')
        before='bool bRemoveParticle;'
        if result.count(before)!=1:raise ValueError('Pinned particle system loop differs')
        result=result.replace(before,before+'''\n        const float particleStep=CTimer::GetTimeStep();
        const bool timedMotion=ExtendedFrameRate(FrEffects) && particleStep<50.0f/30.0f;
        const auto motion=gta2k::ParticleMotionStep(particleStep,psystem->m_nFrictionDecceleration);
        const int friction=psystem->m_nFrictionDecceleration;
        const bool damp=friction==50||friction==80||friction==90||friction==95||friction==96||friction==99;
        const float particleDamping=damp?pow(friction/100.0f,particleStep):1.0f;
        const float gravity=psystem->m_fGravitationalAcceleration;''')
        before='particle->m_vecVelocity.z -= psystem->m_fGravitationalAcceleration * CTimer::GetTimeStep();'
        if result.count(before)!=2:raise ValueError('Pinned particle gravity differs')
        result=result.replace(before,'particle->m_vecVelocity.z -= psystem->m_fGravitationalAcceleration * (timedMotion?motion.velocityTime:particleStep);')
        import re
        arrays=re.findall(r'RwRaster\s+\*(\w+)\[([^\]]+)\];',result)
        if len(arrays)!=12:raise ValueError('Pinned particle raster arrays differ')
        helper='static int Gta2kParticleRasterCount(RwRaster** frames){\n'
        for array,size in arrays:helper+='    if(frames=='+array+')return ARRAY_SIZE('+array+');\n'
        helper+='    return frames?1:0;\n}\n'
        before='void CParticle::ReloadConfig()'
        if result.count(before)!=1:raise ValueError('Pinned particle init differs')
        result=result.replace(before,helper+before)
        before='tParticleSystemData *psystem = &mod_ParticleSystemManager.m_aParticles[type];'
        if result.count(before)!=1:raise ValueError('Pinned particle configuration differs')
        result=result.replace(before,before+'''\n    const int lastRaster=Max(0,Gta2kParticleRasterCount(psystem->m_ppRaster)-1);
    psystem->m_nStartAnimationFrame=Min(int(psystem->m_nStartAnimationFrame),lastRaster);
    psystem->m_nFinalAnimationFrame=Max(int(psystem->m_nStartAnimationFrame),Min(int(psystem->m_nFinalAnimationFrame),lastRaster));''')
        before='frames[particle->m_nCurrentFrame]'
        if result.count(before)!=1:raise ValueError('Pinned animated raster access differs')
        result=result.replace(before,'frames[Min(int(particle->m_nCurrentFrame),Gta2kParticleRasterCount(frames)-1)]')
        result='#include "ParticleMotion.hpp"\n'+result
    if name=='Explosion.cpp':
        before='if (CTimer::GetTimeInMilliseconds() > explosion.m_fStartTime) {'
        if result.count(before)!=1:raise ValueError('Pinned car-explosion secondary timer differs')
        result=result.replace(before,'if (ExtendedTick(FrEffects) && CTimer::GetTimeInMilliseconds() > explosion.m_fStartTime) {')
    if name=='Automobile.cpp':
        before='m_fFireBlowUpTimer += CTimer::GetTimeStepInMilliseconds();'
        if result.count(before)!=1:raise ValueError('Pinned car-fire burnout timer differs')
        # The integer getter loses fractional milliseconds on every frame.
        # Keep the native path when the effects correction is disabled.
        result=result.replace(before,'m_fFireBlowUpTimer += ExtendedFrameRate(FrEffects)?CTimer::GetTimeStep()*20.f:CTimer::GetTimeStepInMilliseconds();')
    marker='#include "PhotoMode.h"\n' if name=='PhotoMode.cpp' else '#include "common.h"\n'
    if result.count(marker)!=1:raise ValueError('Pinned FPS include differs: '+name)
    return patch_fps_details(name,result.replace(marker,marker+legacy.INCLUDE,1))
