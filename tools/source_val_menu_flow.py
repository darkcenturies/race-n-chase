"""Generic frontend rows/input are native; profile/save-flow decisions in .val."""
from tools.source_val_campaign import one


def patch(files):
    path='src/core/Frontend.h';text=files[path].decode('latin1')
    text=one(text,'\tMENUPAGE_UNK,','\tMENUPAGE_MOD_LIST,\n\tMENUPAGE_MOD_TEXT,\n\tMENUPAGE_UNK,')
    files[path]=text.encode('latin1')
    path='src/core/MenuScreensCustom.cpp';text=files[path].decode('latin1')
    text=one(text,'   // MENUPAGE_UNK','''   {"VF_PROF",MENUPAGE_START_MENU,MENUPAGE_START_MENU,nil,nil,
        MENUACTION_CHANGEMENU,"FEDS_TB",{nil,SAVESLOT_NONE,MENUPAGE_START_MENU},
    },
    {"",MENUPAGE_START_MENU,MENUPAGE_START_MENU,nil,nil,
        MENUACTION_CHANGEMENU,"FEDS_TB",{nil,SAVESLOT_NONE,MENUPAGE_START_MENU},
    },
   // MENUPAGE_UNK''')
    files[path]=text.encode('latin1')
    path='src/core/Frontend.cpp';text='#include "MenuFlowHost.h"\n'+files[path].decode('latin1')
    marker='\tif (m_nCurrOption == 0 && aScreens[m_nCurrScreen].m_aEntries[0].m_Action == MENUACTION_LABEL)'
    text=one(text,marker,'    Re3PrepareCampaignMenu(*this);\n'+marker)
    marker='\tif (m_nMousePosY > SCREEN_HEIGHT) m_nMousePosY = SCREEN_HEIGHT;'
    text=one(text,marker,marker+'\n    if(Re3CampaignMenuInput(*this))return;')
    files[path]=text.encode('latin1')
