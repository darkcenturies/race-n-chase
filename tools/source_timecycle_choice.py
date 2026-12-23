"""Two live timecycle choices; preserve the current resolver and default look."""
from tools.source_graphics_tweaks import one


def patch_timecycle_choice(name,s):
    if name=='Timecycle.cpp':
        s='#include "TimecycleChoice.h"\n'+s
        start=s.index('\tCFileMgr::SetDir("DATA");',s.index('CTimeCycle::Initialise(void)'))
        end=s.index('\n\tline[0]',start)
        s=s[:start]+'''    const bool reloading=Gta2kTimecycleReloading();
    const auto previousFog=m_FogReduction;
    if(!Gta2kLoadTimecycle(work_buff,sizeof(work_buff)))return;
'''+s[end:]
        s=one(s,'\tm_FogReduction = 0;','\tm_FogReduction = reloading?previousFog:0;')
    elif name=='MenuScreensCustom.cpp':
        s='#include "TimecycleChoice.h"\n'+s
        s=one(s,'static const char* gta2kHorizonChoices[]=',
            'static const char* gta2kTimecycleNames[]={"FM_TDEF","FM_TBET"};\nstatic const char* gta2kHorizonChoices[]=')
        marker='        MENUACTION_CFO_SELECT,"FM_HOR"'
        s=one(s,marker,'        MENUACTION_CFO_SELECT,"FM_TCYC",{new CCFOSelect(&Gta2kTimecycle,nil,nil,gta2kTimecycleNames,2,false,Gta2kTimecycleChanged)},\n'+marker)
        s=one(s,'    Gta2kShadowMode=2;','    Gta2kTimecycleChanged(Gta2kTimecycle,0);\n    Gta2kShadowMode=2;')
    return s
