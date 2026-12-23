"""Bind native population lifetime to map-authored campaign industry policy."""
from pathlib import Path


def patch_ped_render(engine):
    key='src/peds/Ped.cpp'
    source=engine[key]
    start=source.index(b'CPed::Render(void)')
    end=source.index(b'CPed::CheckAroundForPossibleCollisions(void)',start)
    body=source[start:end]
    entry=b'\tCEntity::Render();'
    if body.count(entry)!=1:
        raise ValueError('Pinned pedestrian body render entry changed')
    scoped=b'    {\n        Re3IndustryShockShade shock(*this);\n        CEntity::Render();\n    }'
    engine[key]=b'#include "IndustryHost.h"\n'+source[:start]+body.replace(entry,scoped)+source[end:]


def patch(engine):
    root=Path(__file__).resolve().parents[1]
    for name in ('IndustryHost.h','IndustryHost.cpp','IndustryService.h','IndustryPlume.h','IndustryArc.h','IndustryArcDraw.inc'):
        engine['src/extras/'+name]=(root/'src/mod_api'/name).read_bytes()
    key='src/entities/Entity.cpp';source=engine[key]
    hook=b'CEntity::Render(void)\n{'
    if source.count(hook)!=1:raise ValueError('Pinned entity render entry changed')
    engine[key]=b'#include "IndustryHost.h"\n'+source.replace(hook,hook+b'\n    Re3IndustryPipeMotion industryMotion(*this);')
    # The sorted world renderer bypasses CEntity::Render. Scope motion
    # around submission so even deferred meshes copy the animated matrix.
    key='src/renderer/Renderer.cpp';source=engine[key]
    draw=b'CRenderer::RenderOneBuilding(CEntity *ent, float camdist)\n{'
    if source.count(draw)!=1:raise ValueError('Pinned sorted building render entry changed')
    engine[key]=b'#include "IndustryHost.h"\n'+source.replace(draw,draw+b'\n    Re3IndustryPipeMotion industryMotion(*ent);')
    key='src/core/Game.cpp'
    source=engine[key]
    hook=b'\t\tCWorld::Process();'
    if source.count(hook)!=1:raise ValueError('Pinned world update entry changed')
    source=b'#include "IndustryHost.h"\n'+source.replace(hook,hook+b'\n        Re3IndustryUpdate();')
    shutdown=b'\tRe3ModHostEvent(RE3_MOD_GAME_SHUTDOWN);'
    if source.count(shutdown)!=2:raise ValueError('Pinned game shutdown entries changed')
    source=source.replace(shutdown,b'\tRe3IndustryReset();\n'+shutdown)
    engine[key]=source
    key='src/renderer/SpecialFX.cpp';source=engine[key]
    hook=b'\tCBulletTraces::Render();'
    if source.count(hook)!=1:raise ValueError('Pinned special-effects render entry changed')
    engine[key]=b'#include "IndustryHost.h"\n'+source.replace(hook,hook+b'\n    Re3IndustryRenderArcs();')
    # A per-call distance replaces only the donor's creation gate. Existing
    # emitters retain their cfg range and the shared pool/render lifecycle.
    key='src/renderer/Particle.h';source=engine[key]
    old=b'RwRGBA const &color, int32 nRotationSpeed = 0, int32 nRotation = 0, int32 nCurFrame = 0, int32 nLifeSpan = 0);'
    if source.count(old)!=1:raise ValueError('Pinned particle colour overload changed')
    engine[key]=source.replace(old,old[:-2]+b', float createRange = 0.0f);')
    key='src/renderer/Particle.cpp';source=engine[key]
    replacements=[
        (b'RwRGBA const &color, int32 nRotationSpeed, int32 nRotation, int32 nCurFrame, int32 nLifeSpan)',b'RwRGBA const &color, int32 nRotationSpeed, int32 nRotation, int32 nCurFrame, int32 nLifeSpan, float createRange)'),
        (b'if ( psystem->m_fCreateRange != 0.0f && psystem->m_fCreateRange < ( TheCamera.GetPosition() - vecPos ).MagnitudeSqr() )',b'const float creationRangeSq = createRange > 0.0f ? createRange * createRange : psystem->m_fCreateRange;\n\tif ( creationRangeSq != 0.0f && creationRangeSq < ( TheCamera.GetPosition() - vecPos ).MagnitudeSqr() )'),
        (b'RwRaster *curFrame = *frames;',b'RwRaster *curFrame = *frames;\n                if(Re3IndustryOwnsParticle(particle))curFrame=gpCloudRaster4;'),
        (b'\t\t\tbRemoveParticle = false;',b'\t\t\tbRemoveParticle = false;\n            if(Re3IndustryParticle(particle,bRemoveParticle))continue;'),
        (b'void CParticle::Initialise()\n{',b'void CParticle::Initialise()\n{\n    Re3IndustryForgetParticles();'),
        (b'void CParticle::Shutdown()\n{',b'void CParticle::Shutdown()\n{\n    Re3IndustryForgetParticles();'),
        (b'void CParticle::RemoveParticle(CParticle *pParticle, CParticle *pPrevParticle, tParticleSystemData *pPSystemData)\n{',b'void CParticle::RemoveParticle(CParticle *pParticle, CParticle *pPrevParticle, tParticleSystemData *pPSystemData)\n{\n    Re3IndustryForgetParticle(pParticle);')]
    for old,new in replacements:
        if source.count(old)!=1:raise ValueError('Pinned industry particle lifecycle entry changed: '+repr(old))
        source=source.replace(old,new)
    engine[key]=b'#include "IndustryHost.h"\n'+source
