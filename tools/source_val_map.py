"""Campaign map policy through copied facts; radar and scissor ownership native."""
from pathlib import Path
from tools.source_graphics_tweaks import one
ROOT=Path(__file__).resolve().parents[1]

def patch(files):
    for name in ('MapService.h','MapHost.h','MapHost.cpp','UiClipHost.h','UiClipHost.cpp'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    path='src/core/Frontend.cpp';s=files[path].decode()
    s=one(s,'#include "common.h"','#include "common.h"\n#include "MapHost.h"')
    s=one(s,'CMenuManager::Draw()\n{','CMenuManager::Draw()\n{\n#ifdef MENU_MAP\n    if(m_nCurrScreen==MENUPAGE_MAP && Re3CampaignDrawMap(*this))return;\n#endif')
    marker='\tstatic bool menuOptionAdded = false;'
    s=one(s,marker,marker+'\n    if(!menuOptionAdded && Re3MapSetting(0)>=0){FrontendOptionSetCursor(MENUPAGE_PAUSE_MENU,2,false);FrontendOptionAddBuiltinAction("FEG_MAP",MENUACTION_CHANGEMENU,MENUPAGE_MAP,SAVESLOT_NONE);menuOptionAdded=true;}')
    files[path]=s.encode()
    path='src/core/Radar.cpp';s='#include "MapHost.h"\n'+files[path].decode()
    for signature in ('void CRadar::ShowRadarTrace(float x, float y, uint32 size, uint8 red, uint8 green, uint8 blue, uint8 alpha)',
                      'void CRadar::ShowRadarTraceWithHeight(float x, float y, uint32 size, uint8 red, uint8 green, uint8 blue, uint8 alpha, uint8 mode)'):
        s=one(s,signature+'\n{',signature+'\n{\n    Re3MapRecordObjective(x,y,red,green,blue);')
    s=one(s,'void CRadar::DrawRadarSprite(uint16 sprite, float x, float y, uint8 alpha)\n{','void CRadar::DrawRadarSprite(uint16 sprite, float x, float y, uint8 alpha)\n{\n    Re3MapRecordIcon(sprite,x,y);')
    marker='void RemoveMapSection(int32 x, int32 y)\n{'
    s=one(s,marker,marker+'\n    if(FrontEndMenuManager.m_bMenuActive && FrontEndMenuManager.m_nCurrScreen==MENUPAGE_MAP && Re3MapSetting(0)>=0)return;')
    files[path]=s.encode()

def library(files,renderer):
    if renderer!='d3d11':return
    path='vendor/librw/src/d3d/d3d11device.cpp';s=files[path].decode('latin1')
    s=one(s,'static bool32 rasterizerDirty;','static bool32 rasterizerDirty;\n        static bool re3ScissorEnabled=false;')
    marker='\t\t\tdesc.MultisampleEnable = d3d11Globals.present.SampleDesc.Count > 1;'
    s=one(s,marker,'\t\t\tdesc.ScissorEnable = re3ScissorEnabled;\n'+marker)
    marker='\n\t\tstatic void\n\t\t\tapplySamplerState( void )'
    s=one(s,marker,'''
        bool re3GetScissor(){return re3ScissorEnabled;}
        void re3SetScissor(bool enabled){
            if(re3ScissorEnabled!=enabled){re3ScissorEnabled=enabled;rasterizerDirty=1;}
            applyRasterizerState();
        }
'''+marker)
    files[path]=s.encode('latin1')
