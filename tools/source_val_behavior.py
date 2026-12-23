"""Bind retained sound assignments and custom particle choices to campaign.val.

Fire, flying parts and smoke have their own authored policies and migration
groups. This preserves the native primitives without linking those policies
into the base or silently claiming those groups are ported.
"""
from pathlib import PurePosixPath
from tools.source_gta3d_behavior import patch_gta3d_behavior,once


def patch(files):
    for path,data in tuple(files.items()):
        name=PurePosixPath(path).name
        if name=='AudioLogic.cpp':
            files[path]=patch_gta3d_behavior(name,data.decode('latin1')).encode('latin1')
        elif name=='ParticleObject.cpp':
            source='#include "Gta3dBehavior.h"\n'+data.decode('latin1')
            source=once(source,'#endif\n\t\t\n\t\ti++;\n\t}\n\t\n\treturn true;',
                '#endif\n        dst->m_nSkipFrames=Gta2kGta3dParticleSkip(dst->m_Type,dst->m_nSkipFrames);\n        dst->m_nNumEffectCycles=Gta2kGta3dParticleCycles(dst->m_Type,dst->m_nNumEffectCycles);\n\t\ti++;\n\t}\n\treturn true;')
            files[path]=source.encode('latin1')
        elif name=='Boat.cpp':
            source='#include "Gta3dBehavior.h"\n'+data.decode('latin1')
            call='CParticle::AddParticle(PARTICLE_BOAT_SPLASH, propellerWorld, jetDir, nil, 0.0f, jetColor);'
            files[path]=once(source,call,'if(Gta2kGta3dBoatPropellerSplash())'+call).encode('latin1')
        elif name=='Automobile.cpp':
            source='#include "Gta3dBehavior.h"\n'+data.decode('latin1')
            for old,new in [
                ('\t\t\t\tPARTICLE_WHEEL_WATER,','\t\t\t\tGta2kGta3dParticles()?PARTICLE_WATERSPRAY:PARTICLE_WHEEL_WATER,'),
                ('if ( CWeather::WetRoads > 0.01f','if ( ExtendedTick(FrEffects) && CWeather::WetRoads > 0.01f'),
                ('if ( ( (CTimer::GetFrameCounter() + i) & 3 ) == 0 )','if ( ExtendedTick(FrEffects) && ((ExtendedTickCounter(FrEffects) + i) & 3) == 0 )'),
                ('if((CTimer::GetFrameCounter() & 0xF) == 0)','if((ExtendedTickCounter(FrEffects) & 0xF) == 0)')]:
                source=once(source,old,new)
            files[path]=source.encode('latin1')
