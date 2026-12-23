"""Keep output/interface choices separate from rendering and population choices."""
from tools.source_distances import one


def patch_settings_menu(name, s):
    if name == 'postfx.cpp':
        s = one(s, 'int CPostFX::EffectSwitch = POSTFX_NORMAL;', 'int CPostFX::EffectSwitch = POSTFX_OFF;')
        s='#include "GameplayBlur.h"\n'+s
        s=one(s,'#include "common.h"','#include "common.h"\n#include "CutsceneMgr.h"')
        s=one(s,'const bool timedBlur = MotionBlurOn && EffectSwitch == POSTFX_NORMAL &&',
            '''const bool scriptedIntro = type==MOTION_BLUR_INTRO || type==MOTION_BLUR_INTRO2 ||
        type==MOTION_BLUR_INTRO3 || type==MOTION_BLUR_INTRO4 ||
        (type==MOTION_BLUR_SECURITY_CAM && !strcasecmp(CCutsceneMgr::GetCutsceneName(),"BET"));
    // With the colour filter disabled, preserve the script's feedback strength
    // without reintroducing the intro colour tint. Normal retains native tint.
    if(EffectSwitch==POSTFX_OFF && scriptedIntro)bluralpha=Max(bluralpha,blur);
    const bool cinematicGameplay = scriptedIntro || ((Gta2kGameplayBlur==1 || bluralpha>0) &&
        (type==MOTION_BLUR_NONE || type==MOTION_BLUR_LIGHT_SCENE));
    const bool timedBlur = MotionBlurOn && (EffectSwitch == POSTFX_NORMAL ||
        (EffectSwitch == POSTFX_OFF && cinematicGameplay)) &&''')
        s=one(s,'type * 8 + EffectSwitch,','type * 8 + EffectSwitch + Gta2kGameplayBlur * 64,')
        s=one(s,'\t\t// no actual rendering here\n\t\tbreak;','''        if(timedBlur && !bJustInitialised)
            Re3RenderTimedBlur(255,255,255,0,bluralpha,timing.seconds);
        break;''')
        s=one(s,'    const double now = std::chrono::duration<double>(', '    double now = std::chrono::duration<double>(')
        s=one(s,'    const auto timing = extendedBlurClock.Update(now, timedBlur,','''#ifdef GTA2K_SOURCE_TESTING
    if(extendedGameplayTestTime>=0)now=extendedGameplayTestTime;
#endif
    const auto timing = extendedBlurClock.Update(now, timedBlur,''')
    if name == 'Camera.cpp':
        s='#include "GameplayBlur.h"\n'+s
        s=one(s,'\tif(m_BlurType == 0)\n\t\treturn;',
            '\tif(m_BlurType == MOTION_BLUR_NONE && Gta2kGameplayBlur!=1 && m_imotionBlurAddAlpha==0)\n\t\treturn;')
        s=one(s,'m_motionBlur, m_BlurType, m_imotionBlurAddAlpha);','''m_motionBlur, m_BlurType, gta2k::GameplayBlurAlpha(m_imotionBlurAddAlpha,
            Gta2kGameplayBlur,m_BlurType==MOTION_BLUR_NONE || m_BlurType==MOTION_BLUR_LIGHT_SCENE,
            m_ScreenReductionPercentage>0.0f));''')
    if name == 'MenuScreensCustom.cpp':
        s='#include "GameplayBlur.h"\n'+s
        marker='\t\tMENUACTION_CFO_SELECT, "FED_MBL", { new CCFOSelect((int8*)&CPostFX::MotionBlurOn, "Graphics", "MotionBlur", off_on, 2, false) },'
        s=one(s,marker,marker+' \\\n        MENUACTION_CFO_SELECT,"FM_GBL",{new CCFOSelect(&Gta2kGameplayBlur,"Graphics","GameplayBlur",gta2kGameplayBlurNames,2,false)},')
        s='static const char* gta2kGameplayBlurNames[]={"FM_NORM","FM_CINE"};\n'+s
        # Keep the legacy combined page for builds without a Graphics page.
        start = s.index('#else\n\t// MENUPAGE_DISPLAY_SETTINGS = 6')
        end = s.index('// MENUPAGE_LANGUAGE_SETTINGS = 7', start)
        display = s[start:end]
        render_start = display.index('        MENUACTION_CFO_SLIDER,"FM_BLOD"')
        render_end = display.index('\t\tCUTSCENE_BORDERS_TOGGLE', render_start)
        population = display[render_start:render_end].replace('MENUPAGE_DISPLAY_SETTINGS', 'MENUPAGE_GRAPHICS_SETTINGS')
        display = display[:render_start] + display[render_end:]
        gfx_start = s.index('// MENUPAGE_GRAPHICS_SETTINGS\n')
        resolution_start = s.index('#ifndef GTA_HANDHELD', gfx_start)
        resolution_end = s.index('\t\tMENUACTION_FRAMESYNC,', resolution_start)
        output = s[resolution_start:resolution_end].replace('MENUPAGE_GRAPHICS_SETTINGS', 'MENUPAGE_DISPLAY_SETTINGS')
        display = one(display, '\t\tMENUACTION_BRIGHTNESS,', output + '\t\tMENUACTION_BRIGHTNESS,')
        s = s[:start] + display + s[end:]
        gfx_start = s.index('// MENUPAGE_GRAPHICS_SETTINGS\n')
        resolution_start = s.index('#ifndef GTA_HANDHELD', gfx_start)
        resolution_end = s.index('\t\tMENUACTION_FRAMESYNC,', resolution_start)
        s = s[:resolution_start] + population + s[resolution_end:]
        # These advanced controls are overridden/clamped by the selected world
        # horizon and are misleading as ordinary user-facing distance sliders.
        import re
        s = re.sub(r'^.*MENUACTION_CFO_SLIDER,"FM_(?:VDST|FGST|FGEN)"[^\n]*\n', '', s, flags=re.M)
        s = s.replace('\t\tISLAND_LOADING_SELECTOR\n', '')
        # Make the neutral density exactly reachable in sixteen keyboard steps.
        s = s.replace('0.2f, 3.4f, PedDensityChange', '0.5f, 2.5f, PedDensityChange')
        s = s.replace('0.2f, 3.4f, CarDensityChange', '0.5f, 2.5f, CarDensityChange')
        s = s.replace('// 0.2f - 3.4f makes it possible to have 1.0f somewhere inbetween','// 50-250%, with the native 100% exactly reachable in sixteen steps.')
        marker='        MENUACTION_CFO_SELECT,"FM_HOR"'
        s=one(s,marker,'        MENUACTION_CFO_SLIDER,"FM_FPS",{new CCFOSlider(&Gta2kFrameLimit,nil,nil,30.f,270.f,Gta2kFrameLimitChanged)},\n'+marker)
        a = s.index('void RestoreDefGraphics(int8 action) {')
        b = s.index('\nstatic const char* gta2kMapPalettes', a)
        s = s[:a] + '''float Gta2kFrameLimit=270.f;
static void Gta2kFrameLimitChanged(float,float value){
    Gta2kFrameLimit=Clamp(floorf(value/15.f+.5f)*15.f,30.f,270.f);
    RsGlobal.maxFPS=int(Gta2kFrameLimit);
}
void PedDensityChange(float,float);
void CarDensityChange(float,float);
void MultiSamplingButtonPress(int8);
void RestoreDefGraphics(int8 action) {
    if(action!=FEOPTION_ACTION_SELECT)return;
    Gta2kDistanceDefaults(true);Gta2kDistanceDefaults(false);
    auto before=Gta2kHorizonMode;Gta2kHorizonMode=0;Gta2kHorizonChanged(before,0);
    Gta2kShadowMode=2;
    Gta2kShadowBudget=1024.f;
    CMenuManager::m_PrefsLOD=CRenderer::ms_lodDistScale=1.2f;
#ifdef PED_CAR_DENSITY_SLIDERS
    CIniFile::PedNumberMultiplier=CIniFile::CarNumberMultiplier=1.f;
    PedDensityChange(0,1.f);CarDensityChange(0,1.f);
#endif
    CMenuManager::m_PrefsFrameLimiter=false;
    Gta2kFrameLimit=270.f;RsGlobal.maxFPS=270;
    CMenuManager::m_PrefsVsyncDisp=CMenuManager::m_PrefsVsync=false;
#ifdef EXTENDED_COLOURFILTER
    CPostFX::EffectSwitch=CPostFX::POSTFX_OFF;CPostFX::MotionBlurOn=true;Gta2kGameplayBlur=0;
#endif
#ifdef MULTISAMPLING
    // AA needs device recreation and is locked while a game is loaded.
    int maximum=RwD3D8EngineGetMaxMultiSamplingLevels(),level=0;
    while(maximum>1){++level;maximum>>=1;}
    FrontEndMenuManager.m_nDisplayMSAALevel=FrontEndMenuManager.m_bGameNotLoaded?level:FrontEndMenuManager.m_nPrefsMSAALevel;
    if(FrontEndMenuManager.m_bGameNotLoaded)MultiSamplingButtonPress(FEOPTION_ACTION_SELECT);
#endif
    Gta2kSaveSettings();FrontEndMenuManager.SaveSettings();
}
''' + s[b:]
        a = s.index('void RestoreDefDisplay(int8 action) {')
        b = s.index('\n#ifdef NO_ISLAND_LOADING\nconst char', a)
        display = s[a:b]
        display = display.replace('    if(action==FEOPTION_ACTION_SELECT)Gta2kDistanceDefaults(false);\n', '')
        display = display.replace('\t#ifdef PED_CAR_DENSITY_SLIDERS\n\t\tCIniFile::LoadIniFile();\n\t#endif\n', '')
        display = display.replace('\t\tCMenuManager::m_PrefsLOD = 1.2f;\n\t\tCRenderer::ms_lodDistScale = 1.2f;\n', '')
        display = one(display, '\t\tCMenuManager::m_PrefsBrightness = 256;', '''        CMenuManager::m_PrefsUseWideScreen=false;
        FrontEndMenuManager.m_nDisplayVideoMode=FrontEndMenuManager.m_nPrefsVideoMode;
#ifdef EX_GPS
        CMenuManager::m_PrefsGPS=true;
#endif
        CMenuManager::m_PrefsBrightness = 256;''')
        display = one(display, '\t\tFrontEndMenuManager.SaveSettings();', '\t\tGta2kSaveSettings();FrontEndMenuManager.SaveSettings();')
        return s[:a] + display + s[b:]
    if name == 're3.cpp':
        s='#include "GameplayBlur.h"\nextern float Gta2kFrameLimit;\n'+s
        marker='\tReadIniIfExists("Rendering", "MaxFPS", &RsGlobal.maxFPS);'
        s=one(s,marker,'    RsGlobal.maxFPS=270;\n'+marker)
        s=one(s,marker,marker+'\n    RsGlobal.maxFPS=Clamp(RsGlobal.maxFPS,30,270);Gta2kFrameLimit=float(RsGlobal.maxFPS);')
        s=one(s,marker,marker+'\n    ReadIniIfExists("Graphics","GameplayBlur",&Gta2kGameplayBlur);\n    if(Gta2kGameplayBlur<0 || Gta2kGameplayBlur>1)Gta2kGameplayBlur=0;')
        a=s.index('\t// These work only if we have neo folder')
        b=s.index('\t// Add outsourced language translations',a)
        s=s[:a]+'\tint fd; // Optional render pipelines stay in re3.ini.\n\n'+s[b:]
        # An advanced INI control must continue loading even without a CFO row.
        s = one(s, '\tReadIniIfExists("Graphics", "Trails", &CMBlur::BlurOn);', '''\tReadIniIfExists("Graphics", "Trails", &CMBlur::BlurOn);
#ifdef NO_ISLAND_LOADING
    ReadIniIfExists("Graphics","IslandLoading", &FrontEndMenuManager.m_PrefsIslandLoading);
    FrontEndMenuManager.m_PrefsIslandLoading=Clamp(FrontEndMenuManager.m_PrefsIslandLoading,0,2);
#endif''')
        marker='\tReadIniIfExists("CustomPipesValues", "NeoVehicleShininess", &CustomPipes::VehicleShininess);'
        extra=''
        for key,value in (('VehiclePipeline','VehiclePipeSwitch'),('NeoRimLight','RimlightEnable'),('NeoLightMaps','LightmapEnable'),('NeoRoadGloss','GlossEnable')):
            extra+='    ReadIniIfExists("Graphics","'+key+'", &CustomPipes::'+value+');\n'
        s=one(s,marker,extra+marker)
        marker='\tStoreIni("CustomPipesValues", "NeoVehicleShininess", CustomPipes::VehicleShininess);'
        extra=''
        for key,value in (('VehiclePipeline','VehiclePipeSwitch'),('NeoRimLight','RimlightEnable'),('NeoLightMaps','LightmapEnable'),('NeoRoadGloss','GlossEnable')):
            extra+='    StoreIni("Graphics","'+key+'",CustomPipes::'+value+');\n'
        s=one(s,marker,extra+marker)
        s = one(s, '\tStoreIni("Graphics", "Trails", CMBlur::BlurOn);', '''\tStoreIni("Graphics", "Trails", CMBlur::BlurOn);
#ifdef NO_ISLAND_LOADING
    StoreIni("Graphics","IslandLoading",FrontEndMenuManager.m_PrefsIslandLoading);
#endif''')
        s = one(s, '\t// Fetched in above block, but needs evaluation', '''    CIniFile::PedNumberMultiplier=Clamp(CIniFile::PedNumberMultiplier,.5f,2.5f);
    CIniFile::CarNumberMultiplier=Clamp(CIniFile::CarNumberMultiplier,.5f,2.5f);
\t// Fetched in above block, but needs evaluation''')
    if name == 'CarCtrl.cpp':
        s = one(s, 'NumRandomCars < 30){', 'NumRandomCars < 30 * CIniFile::CarNumberMultiplier){')
    if name == 'Lights.cpp':
        marker = '\tif(CMenuManager::m_PrefsBrightness > 256){'
        s = one(s, marker, '''    if(CMenuManager::m_PrefsBrightness<256){
        // Previously the entire lower half of the brightness bar was inert.
        const float factor=.5f+Max(0,CMenuManager::m_PrefsBrightness)/512.f;
        AmbientLightColourForFrame.red*=factor;AmbientLightColourForFrame.green*=factor;AmbientLightColourForFrame.blue*=factor;
        AmbientLightColourForFrame_PedsCarsAndObjects.red*=factor;AmbientLightColourForFrame_PedsCarsAndObjects.green*=factor;AmbientLightColourForFrame_PedsCarsAndObjects.blue*=factor;
        DirectionalLightColourForFrame.red*=factor;DirectionalLightColourForFrame.green*=factor;DirectionalLightColourForFrame.blue*=factor;
    }
''' + marker)
        s=one(s,'\tGta2kGraphicsLights();','\tif(pAmbient)RpLightSetColor(pAmbient,&AmbientLightColourForFrame);\n\tif(pDirect)RpLightSetColor(pDirect,&DirectionalLightColourForFrame);\n\tGta2kGraphicsLights();')
    if name == 'Game.cpp':
        s=one(s,'''#ifndef GTA_PS2
#ifdef PED_CAR_DENSITY_SLIDERS
\t// Load density values from gta3.ini only if our re3.ini have them 1.f
\tif (CIniFile::PedNumberMultiplier == 1.f && CIniFile::CarNumberMultiplier == 1.f)
#endif
\t\tCIniFile::LoadIniFile();
#endif''','''#if !defined(GTA_PS2) && !defined(PED_CAR_DENSITY_SLIDERS)
    CIniFile::LoadIniFile();
#endif
    // Native menu builds retain re3.ini density, including its saved 1x default.''')
    if name == 'Frontend.cpp':
        # Maximum quality does not imply a frame cap. Keep explicit saved values,
        # while fresh and restored defaults match the owner's uncapped FPS goal.
        for key in ('m_PrefsVsync','m_PrefsVsyncDisp','m_PrefsFrameLimiter'):
            s=one(s,'int8 CMenuManager::'+key+' = 1;','int8 CMenuManager::'+key+' = 0;')
        s=one(s,'int8 CMenuManager::m_nPrefsMSAALevel = 0;','int8 CMenuManager::m_nPrefsMSAALevel = 3;')
        s=one(s,'int8 CMenuManager::m_nDisplayMSAALevel = 0;','int8 CMenuManager::m_nDisplayMSAALevel = 3;')
        # A fresh press must respond immediately, even if a different setting
        # was used during the shared 150 ms held-key repeat interval.
        s=one(s,'if (CTimer::GetTimeInMillisecondsPauseMode() - lastSliderDecrease > 150)', 'if (CPad::GetPad(0)->GetLeftJustDown() || CPad::GetPad(0)->GetDPadLeftJustDown() || CTimer::GetTimeInMillisecondsPauseMode() - lastSliderDecrease > 150)')
        s=one(s,'if (CTimer::GetTimeInMillisecondsPauseMode() - lastSliderIncrease > 150)', 'if (CPad::GetPad(0)->GetRightJustDown() || CPad::GetPad(0)->GetDPadRightJustDown() || CTimer::GetTimeInMillisecondsPauseMode() - lastSliderIncrease > 150)')
        marker='leftText = TheText.Get(aScreens[m_nCurrScreen].m_aEntries[i].m_EntryName);'
        s=one(s,marker,marker+'''
                // Values describe the real multiplier, rather than bar fill.
                const auto& setting=aScreens[m_nCurrScreen].m_aEntries[i];
                if(m_PrefsLanguage==LANGUAGE_AMERICAN && !strcmp(setting.m_EntryName,"FEM_LOD"))leftText=TheText.Get("FM_ODST");
                if(m_PrefsLanguage==LANGUAGE_AMERICAN && !strcmp(setting.m_EntryName,"FEM_PED"))leftText=TheText.Get("FM_PDEN");
                if(m_PrefsLanguage==LANGUAGE_AMERICAN && !strcmp(setting.m_EntryName,"FEM_CAR"))leftText=TheText.Get("FM_TDEN");
                if(m_PrefsLanguage==LANGUAGE_AMERICAN && !strcmp(setting.m_EntryName,"FEM_VSC"))leftText=TheText.Get("FM_VSYN");
                if(setting.m_Action==MENUACTION_CFO_SLIDER && (m_nCurrScreen==MENUPAGE_DISPLAY_SETTINGS || m_nCurrScreen==MENUPAGE_GRAPHICS_SETTINGS)){
                    gta2kCameraLabel.assign(leftText,leftText+UnicodeStrlen(leftText));
                    char suffix[32];sprintf(suffix," (%.0f%%)",*(float*)setting.m_CFOSlider->value*100.f);
                    if(!strcmp(setting.m_EntryName,"FM_FPS"))sprintf(suffix," (%.0f FPS)",*(float*)setting.m_CFOSlider->value);
                    if(!strcmp(setting.m_EntryName,"FM_SBGT"))sprintf(suffix," (%.0f)",*(float*)setting.m_CFOSlider->value);
                    for(auto* ch=suffix;*ch;++ch)gta2kCameraLabel.push_back(*ch);
                    gta2kCameraLabel.push_back(0);leftText=gta2kCameraLabel.data();
                }
''')
    return s
