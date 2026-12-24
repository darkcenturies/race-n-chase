"""Bind module-described settings to native menu/device primitives."""
from pathlib import Path
from tools.source_distances import one
ROOT=Path(__file__).resolve().parents[1]
def patch(files):
    for name in ('SettingsHost.cpp','SettingsHost.h','SettingsService.h','ModListScroll.h','SettingsScroll.h'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    path='src/core/Frontend.h';s=files[path].decode('utf8')
    s=one(s,'\tMENUPAGE_UNK,',''.join('\tMENUPAGE_MOD_SETTINGS_'+str(i)+',\n' for i in range(11))+'\tMENUPAGE_UNK,')
    files[path]=s.encode('utf8')
    path='src/core/MenuScreensCustom.cpp';s=files[path].decode('utf8')
    # The clean baseline already supplies the enum's Photo Mode slot.
    s=one(s,'   // MENUPAGE_UNK',''.join('    {"",MENUPAGE_OPTIONS,MENUPAGE_OPTIONS,nil,nil},\n' for _ in range(11))+'   // MENUPAGE_UNK')
    marker='void MultiSamplingButtonPress(int8 action) {'
    s=one(s,marker,marker+'''
    if(!FrontEndMenuManager.m_bGameNotLoaded && action!=FEOPTION_ACTION_FOCUSLOSS)return;
    if(action==FEOPTION_ACTION_SELECT && CPad::GetPad(0)->GetLeftMouseJustDown())
        MultiSamplingButtonPress(FEOPTION_ACTION_RIGHT);''')
    s=one(s,'while (maxAA != 1)', 'while (maxAA > 1)')
    s=one(s,'#include "common.h"','#include "common.h"\n#include "Pad.h"');files[path]=s.encode('utf8')
    path='src/core/Frontend.cpp';s='#include "SettingsHost.h"\n'+files[path].decode('utf8')
    s=one(s,'CMenuManager::Draw()\n{','CMenuManager::Draw()\n{\n    Re3SettingsPrepare();')
    s=one(s,'    Re3PrepareCampaignMenu(*this);','    Re3SettingsPrepare();\n    Re3PrepareCampaignMenu(*this);')
    s=one(s,'    if(Re3CampaignMenuInput(*this))return;', '    if(Re3CampaignMenuInput(*this))return;\n    if(Re3ModListInput(*this))return;\n    if(Re3SettingsScrollInput(*this))return;')
    s=one(s,'#define MAX_VISIBLE_OPTION 12','#define MAX_VISIBLE_OPTION Re3SettingsVisibleRows(12)')
    s=one(s,'            const bool campaignRow=Re3CampaignMenuItem','            Re3SettingsRowText(*this,i,leftText,rightText,campaignDisabled);\n            const bool campaignRow=Re3CampaignMenuItem')
    for direction in ('Decrease','Increase'):
        pad='Left' if direction=='Decrease' else 'Right'
        marker='if (CTimer::GetTimeInMillisecondsPauseMode() - lastSlider'+direction+' > 150)'
        s=one(s,marker,'if (CPad::GetPad(0)->Get'+pad+'JustDown() || CPad::GetPad(0)->GetDPad'+pad+'JustDown() || CTimer::GetTimeInMillisecondsPauseMode() - lastSlider'+direction+' > 150)')
    s=one(s,'CMenuManager::DisplayHelperText()\n{','CMenuManager::DisplayHelperText()\n{\n    if(Re3SettingsPageActive() && m_nHelperTextMsgId==0)return;')
    s=s.replace('#define SCROLLBAR_RIGHT_X 36.0f','#define SCROLLBAR_RIGHT_X 16.0f').replace('#define SCROLLBAR_WIDTH 9.5f','#define SCROLLBAR_WIDTH 14.0f')
    s=one(s,'	if (SCREEN_HAS_AUTO_SCROLLBAR) {\n		// Scrollbar background','	if (SCREEN_HAS_AUTO_SCROLLBAR && !Re3SettingsPageActive()) {\n		// Scrollbar background')
    advance='nextYToUse += campaignRow?lineHeight:lineHeight*CFont::GetNumberLines(MENU_X_LEFT_ALIGNED(60.f),MENU_Y(nextYToUse),leftText);'
    s=one(s,advance,advance+'\n            if(!strcmp(aScreens[m_nCurrScreen].m_aEntries[i].m_EntryName,"FM_LOGO"))nextYToUse+=36;')
    files[path]=s.encode('utf8')
    path='src/extras/MenuPresentationHost.cpp';s='#include "SettingsHost.h"\n'+files[path].decode('utf8')
    s=one(s,'    uint32_t flags=0;','    uint32_t flags=Re3SettingsPageActive()?RE3_MENU_SETTINGS:0;')
    s=one(s,'    if(!service->layout(service->user,&frame,&layout))return false;', '    if(!service->layout(service->user,&frame,&layout))return false;\n    layout.row_step=Re3SettingsRowStep(layout.row_step);')
    s=one(s,'service->draw_frame(service->user,&frame);}','service->draw_frame(service->user,&frame);if(frame.presentation_flags&RE3_MENU_SETTINGS)Re3SettingsHelp(frame,Re3MenuCanvas());}')
    # The renderer draws the module-selected settings track below each value;
    # its original hit box remains the native increase/decrease primitive.
    s=one(s,'    float ignored=0;Re3CampaignMenuSlider(left,top,','    float ignored=0;const bool settings=Re3SettingsPageActive();Re3CampaignMenuSlider(left,settings?Re3CampaignMenuY(y+Re3SettingsTrack(0,0)):top,')
    s=s.replace('Re3CampaignMenuY(layout.row_step*.1f),Re3CampaignMenuY(layout.row_step*.9f),','Re3CampaignMenuY(Re3SettingsTrack(layout.row_step*.1f,1)),Re3CampaignMenuY(Re3SettingsTrack(layout.row_step*.9f,1)),')
    files[path]=s.encode('utf8')
    path='src/core/re3.cpp';s='#include "SettingsHost.h"\n'+files[path].decode('utf8')
    s=one(s,'bool LoadINISettings()\n{','bool LoadINISettings()\n{\n    Re3SettingsNativeDefaults();')
    files[path]=s.encode('utf8')
    path='src/core/Game.cpp';s=files[path].decode('utf8')
    marker='''#ifndef GTA_PS2
#ifdef PED_CAR_DENSITY_SLIDERS
\t// Load density values from gta3.ini only if our re3.ini have them 1.f
\tif (CIniFile::PedNumberMultiplier == 1.f && CIniFile::CarNumberMultiplier == 1.f)
#endif
\t\tCIniFile::LoadIniFile();
#endif'''
    s=one(s,marker,'''#if !defined(GTA_PS2) && !defined(PED_CAR_DENSITY_SLIDERS)
    CIniFile::LoadIniFile();
#endif''');files[path]=s.encode('utf8')
    path='src/rw/Lights.cpp';s='#include "SettingsHost.h"\n'+files[path].decode('utf8')
    marker='\tif(CMenuManager::m_PrefsBrightness > 256){'
    s=one(s,marker,'''    const float re3Brightness=Re3SettingsBrightness(float(CMenuManager::m_PrefsBrightness));
    AmbientLightColourForFrame.red*=re3Brightness;AmbientLightColourForFrame.green*=re3Brightness;AmbientLightColourForFrame.blue*=re3Brightness;
    AmbientLightColourForFrame_PedsCarsAndObjects.red*=re3Brightness;AmbientLightColourForFrame_PedsCarsAndObjects.green*=re3Brightness;AmbientLightColourForFrame_PedsCarsAndObjects.blue*=re3Brightness;
    DirectionalLightColourForFrame.red*=re3Brightness;DirectionalLightColourForFrame.green*=re3Brightness;DirectionalLightColourForFrame.blue*=re3Brightness;
'''+marker)
    s=one(s,'\tRe3EffectsGraphicsLights();','\tif(pAmbient)RpLightSetColor(pAmbient,&AmbientLightColourForFrame);\n\tif(pDirect)RpLightSetColor(pDirect,&DirectionalLightColourForFrame);\n\tRe3EffectsGraphicsLights();')
    files[path]=s.encode('utf8')
