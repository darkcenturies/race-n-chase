"""Native culling, ray and particle primitives bound to campaign visual policy."""
from pathlib import PurePosixPath
from tools.source_horizon import patch_horizon
from tools.source_road_reflections import patch_road_reflections
from tools.source_corona_visibility import patch_corona_visibility
from tools.source_graphics_tweaks import one


def patch_particle_table(files):
    # The composed campaign's particle.cfg includes its original extra row.
    # Keep the native table/raster contract in sync before reading that data.
    from tools.source_gta3d_behavior import patch_gta3d_behavior
    for name in ('ParticleType.h', 'ParticleMgr.cpp'):
        path='src/renderer/'+name
        files[path]=patch_gta3d_behavior(name,files[path].decode('latin1')).encode('latin1')
    path='src/renderer/Particle.cpp'
    files[path]=one(files[path].decode('latin1'),'\t\t\tcase PARTICLE_TEST:\n',
                   '\t\t\tcase PARTICLE_BLOOD_SPLASH:\n\t\t\tcase PARTICLE_TEST:\n').encode('latin1')


def patch(files):
    patch_particle_table(files)
    for path,data in tuple(files.items()):
        name=PurePosixPath(path).name
        if name not in {'Timecycle.cpp','Renderer.cpp','WaterLevel.cpp','Plane.cpp','Streaming.cpp','Coronas.cpp','ParticleMgr.cpp','Automobile.cpp'}:continue
        source=data.decode('latin1')
        source=patch_horizon(name,source)
        source=patch_corona_visibility(name,source)
        source=patch_road_reflections(name,source)
        if name=='Renderer.cpp':
            source='extern bool Re3CampaignEnvironmentAvailable();\n'+source
            source=one(source,'Gta2kDetailScanClip(RwCameraGetFarClipPlane(TheCamera.m_pRwCamera),LOD_DISTANCE + STREAM_DISTANCE)','Gta2kDetailScanClip(RwCameraGetFarClipPlane(TheCamera.m_pRwCamera),Gta2kBuildingLodDistance(LOD_DISTANCE) + STREAM_DISTANCE)')
            start=source.index('CRenderer::SetupBigBuildingVisibility(CEntity *ent)')
            end=source.index('CRenderer::ConstructRenderList',start)
            body=one(source[start:end],'\tif(a){\n\t\tent->bDistanceFade = false;',
                     '\tif(a){\n\t\tif(Re3CampaignEnvironmentAvailable())ent->bDistanceFade = false;')
            source=source[:start]+body+source[end:]
        elif name=='Coronas.cpp':
            source='extern bool Re3CampaignEnvironmentAvailable();\n'+source
            # With no campaign provider, keep the pinned native flare depth state.
            source=one(source,'                    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);',
                       '                    if(Re3CampaignEnvironmentAvailable())RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);')
        if name=='ParticleMgr.cpp':
            if not source.endswith('\n}\n'):raise ValueError('Pinned particle-manager terminator differs')
            source='#include "AlphaSmoke.h"\n'+source[:-3]+'\n    Gta2kAdaptAlphaSmoke(m_aParticles);\n}\n'
        elif name=='Automobile.cpp':
            source='#include "AlphaSmoke.h"\n'+source
            for call in ('CParticle::AddParticle(PARTICLE_ENGINE_SMOKE2, damagePos, CVector(0.0f, 0.0f, 0.0f), nil, 0.5f)',
                         'CParticle::AddParticle(PARTICLE_ENGINE_SMOKE2, damagePos, 0.2f*direction, nil, 0.0f)'):
                source=one(source,call+';','Gta2kPrepareAlphaEngineSmoke('+call+');')
        files[path]=source.encode('latin1')
