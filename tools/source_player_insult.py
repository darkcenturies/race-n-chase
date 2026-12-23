"""Manual access to the surviving GTA III pedestrian gesture."""
from tools.source_world_restorations import replace_once

def patch_player_insult(name,s):
    if name=='Game.cpp':
        s='#include "PlayerInsult.h"\n'+s
        s=replace_once(s,'\tCPad::UpdatePads();','\tCPad::UpdatePads();\n    Gta2kPlayerInsultUpdate();')
        for signature in ('void CGame::ShutDownForRestart(void)','bool CGame::ShutDown(void)'):
            s=replace_once(s,signature+'\n{',signature+'\n{\n    Gta2kPlayerInsultReset();')
    elif name=='Ped.cpp':
        # The native Extended cop reaction may outlive its registered look target.
        marker='\t\tif (ped->m_pLookTarget->IsPed()) {'
        start=s.index('FinishFuckUCB(');end=s.index('\nvoid\nCPed::MoveHeadToLook',start)
        body=s[start:end]
        body=replace_once(body,marker,'\t\tif (!ped->m_pLookTarget)return;\n'+marker)
        s=s[:start]+body+s[end:]
    return s
