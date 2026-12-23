"""World integration of original local PS2 art and an authored performance."""
from tools.source_world_restorations import replace_once

def patch_buskers(name, source):
    if name not in ('Pickups.cpp','Pools.cpp','Game.cpp','Ped.cpp'):return source
    source='#include "Buskers.h"\n'+source
    if name=='Pickups.cpp':
        source=replace_once(source,'CPickups::Update()\n{','CPickups::Update()\n{\n\tGta2kBuskersUpdate();')
    elif name=='Pools.cpp':
        for signature in ('void CPools::SavePedPool(uint8* buf, uint32* size)','void CPools::LoadPedPool(uint8* buf, uint32 size)'):
            source=replace_once(source,signature+'\n{',signature+'\n{\n\tGta2kBuskersClear();')
    elif name=='Game.cpp':
        source=replace_once(source,'void CGame::ShutDownForRestart(void)\n{','void CGame::ShutDownForRestart(void)\n{\n\tGta2kBuskersClear();')
        source=replace_once(source,'void CGame::Process(void) \n{','void CGame::Process(void) \n{\n\tGta2kBuskersPause();')
        source=replace_once(source,'bool CGame::ShutDown(void)\n{','bool CGame::ShutDown(void)\n{\n\tGta2kBuskersReset();')
        source=replace_once(source,'void CGame::InitialiseWhenRestarting(void)\n{','void CGame::InitialiseWhenRestarting(void)\n{\n\tGta2kBuskersClear();')
    elif name=='Ped.cpp':
        start=source.index('CPed::Render(void)');end=source.index('\n}\n',start)
        body=source[start:end];body=replace_once(body,'\tCEntity::Render();','\tGta2kBuskerPose(this);\n\tCEntity::Render();')
        source=source[:start]+body+source[end:]
    return source
