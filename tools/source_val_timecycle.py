"""Keep the pinned native parser; the campaign owns timecycle selection/data."""
from tools.source_timecycle_choice import patch_timecycle_choice
from tools.source_graphics_tweaks import one


def patch(files):
    path='src/renderer/Timecycle.cpp'
    source=files[path].decode('latin1')
    start=source.index('\tCFileMgr::SetDir("DATA");',source.index('CTimeCycle::Initialise(void)'))
    end=source.index('\n\tline[0]',start)
    native=source[start:end]
    source=patch_timecycle_choice('Timecycle.cpp',source)
    source=one(source,'if(!Gta2kLoadTimecycle(work_buff,sizeof(work_buff)))return;',
               'if(!Gta2kLoadTimecycle(work_buff,sizeof(work_buff))){\n        if(Re3CampaignTimecycleAvailable())return;\n'+native+'\n    }')
    files[path]=('extern bool Re3CampaignTimecycleAvailable();\n'+source).encode('latin1')
