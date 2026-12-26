"""Native particle, pool and world primitives for campaign fire/effect policy."""
from pathlib import Path
from tools.source_gta3d_behavior import patch_gta3d_behavior,once
ROOT=Path(__file__).resolve().parents[1]

def clean(source):
    for header in ('ReferenceFire.h','FlyingPartTrails.h','AlphaEditionAssets.h'):
        source=source.replace('#include "'+header+'"','#include "FireHost.h"')
    return source

def patch(files):
    for name in ('FireHost.cpp','FireHost.h','FireService.h'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    files['src/extras/PixelThermalGrid.h']=(ROOT/'src/source/PixelThermalGrid.h').read_bytes()
    files['src/extras/PixelFire.h']=(ROOT/'src/source/PixelFire.h').read_bytes()
    files['src/extras/ParticleDrawOrder.h']=(ROOT/'src/source/ParticleDrawOrder.h').read_bytes()
    for path in ('src/objects/Object.cpp','src/renderer/Coronas.cpp','src/core/Fire.cpp','src/weapons/Explosion.cpp'):
        source=patch_gta3d_behavior(path.rsplit('/',1)[-1],files[path].decode('latin1'))
        if path.endswith('Explosion.cpp'):
            source=source.replace('(Gta2kReferenceFireProfile(PARTICLE_EXPLOSION_MEDIUM)?2.5f:6.0f)','Re3FireExplosionCoronaSize(0,6.0f)')
            source=source.replace('(Gta2kReferenceFireProfile(PARTICLE_EXPLOSION_MEDIUM)?3.0f:8.0f)','Re3FireExplosionCoronaSize(1,8.0f)')
            source=source.replace('explosion.m_fRadius*(Gta2kReferenceFireProfile(PARTICLE_EXPLOSION_MEDIUM)?.25f:1.f)','Re3FireExplosionCoronaSize(2,explosion.m_fRadius)')
            source=source.replace('gpCoronaTexture[Gta2kReferenceFireProfile(PARTICLE_EXPLOSION_MEDIUM)?1:0]','gpCoronaTexture[Re3FireExplosionCoronaTexture(0)]')
            start=source.index('    if(Gta2kReferenceFireProfile(PARTICLE_EXPLOSION_MEDIUM) && Distance(pos,TheCamera.GetPosition())<40.f){')
            end=source.index('\n\tGta2kStartReferenceExplosion',start)
            source=source[:start]+'    Re3FireWeaponBlast(type,pos,colMedExpl,color);'+source[end:]
        files[path]=clean(source).encode('latin1')
    path='src/renderer/Particle.cpp'
    source=files[path].decode('latin1')
    anchor = 'CParticle gParticleArray[MAX_PARTICLES_ON_SCREEN];'
    source=once(source, anchor, anchor + '''
#include "PixelFire.h"
#include "PixelService.h"
static_assert(MAX_PARTICLES_ON_SCREEN == RE3_PIXEL_PARTICLES, "Smoke slot count mismatch");
unsigned FireSlot(const CParticle& p) { return unsigned(&p-gParticleArray); }
uint32& FireBirth(const CParticle& p)
{
    static uint32 times[MAX_PARTICLES_ON_SCREEN]{};
    return times[FireSlot(p)];
}
pixel_fire::Source& FireSource(const CParticle& p)
{
    static pixel_fire::Source sources[MAX_PARTICLES_ON_SCREEN]{};
    return sources[&p - gParticleArray];
}
''')
    # The clean environment capability already extended the native table.
    source=once(source,'\t\t\tcase PARTICLE_BLOOD_SPLASH:\n\t\t\tcase PARTICLE_TEST:\n','\t\t\tcase PARTICLE_TEST:\n')
    source=patch_gta3d_behavior('Particle.cpp',source)
    # Entries are appended in sequence order. Select the comparison policy
    # once per batch, never through the service registry inside std::sort.
    sort='std::sort(drawOrder.begin(),drawOrder.begin()+count,'
    source=once(source,sort,'if(count>1 && Re3FireDepthSort())'+sort)
    source=source.replace('RwTextureRead(','Gta2kEditionParticleTexture(')
    source=once(source,'void CParticle::ReloadConfig()\n{','void CParticle::ReloadConfig()\n{\n    Re3FireBeforeReload();')
    start=source.index('void CParticle::ReloadConfig()');end=source.index('void CParticle::Initialise()',start)
    body=source[start:end];brace=body.rfind('\n}');body=body[:brace]+'\n    Re3FireAfterReload();'+body[brace:];source=source[:start]+body+source[end:]
    files[path]=clean(source).encode('latin1')
    path='src/renderer/ParticleMgr.cpp'
    source='#include "FireHost.h"\n'+files[path].decode('latin1')
    source=once(source,'    Gta2kAdaptAlphaSmoke(m_aParticles);','    Gta2kAdaptAlphaSmoke(m_aParticles);\n    Gta2kAdaptReferenceFire(m_aParticles);')
    files[path]=source.encode('latin1')
    path='src/vehicles/Automobile.cpp';source='#include "FireHost.h"\n'+files[path].decode('latin1')
    source=once(source,'\tif(bRenderScorched)\n\t\tobj->bRenderScorched = true;','\tif(bRenderScorched){\n\t\tobj->bRenderScorched = true;\n\t\tGta2kAttachFlyingPartTrail(obj);\n\t}')
    source=once(source,'\t\t// Blow up car after 5 seconds','\t\tRe3FireVehicleLight(damagePos);\n\t\t// Blow up car after 5 seconds')
    marker='\t\tCVector exhaustPos = mi->m_positions[CAR_POS_EXHAUST];'
    source=once(source,marker,marker+'\n        Gta2kEditionExhaustPosition(this,exhaustPos);')
    files[path]=source.encode('latin1')
