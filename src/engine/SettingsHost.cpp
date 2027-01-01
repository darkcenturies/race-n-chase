#include "common.h"
#include "CollectionFeatures.h"
#include "CollectionModMenu.h"
#include "SettingsHost.h"
#include "MenuHost.h"
#include "ModListScroll.h"
#include "SettingsScroll.h"
#include "MenuPresentationHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "PixelService.h"
#include "PixelHost.h"
#include "FirstPersonClient.h"
#include "Frontend.h"
#include "frontendoption.h"
#include "EffectsHost.h"
#include "FireHost.h"
#include "ShadowHost.h"
#include "PipelineHost.h"
#include "SmaaHost.h"
#include "SpatialHost.h"
#include "VehicleShapeHost.h"
#include "TimecycleChoice.h"
#include "Horizon.h"
#include "IniFile.h"
#include "Renderer.h"
#include "postfx.h"
#include "main.h"
#include "Pad.h"
#include "MapHost.h"
#include "MapService.h"
#include "Timer.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>
#include <vector>
#include <string>
#include <cctype>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
extern int GetOptionCount(int);
extern void PedDensityChange(float,float),CarDensityChange(float,float),MultiSamplingButtonPress(int8),GraphicsGoBack();
namespace {
template<class T> const T* Valid(const T* a){return a && a->size>=sizeof(T) && a->version==1?a:nullptr;}
const Re3CampaignService* Campaign(){const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));return c && c->size>=RE3_CAMPAIGN_BYTES_THROUGH(settings)?c:nullptr;}
const Re3SettingsService* Service(){
 if (!CollectionFeatures::GtaMenu()) return nullptr;
const auto* c=Campaign();return c?Valid(c->settings):nullptr;}
#ifdef RNC_UNIFIED
const Re3PixelService* Pixel(){return nullptr;}
#else
const Re3PixelService* Pixel(){const auto* host=Re3GetModApi(1);return host && host->service?Valid(static_cast<const Re3PixelService*>(host->service("gta2k-pixelgfx",1))):nullptr;}
#endif
int NativePage(uint32_t id){switch(id){case RE3_SETTINGS_DISPLAY:return MENUPAGE_DISPLAY_SETTINGS;case RE3_SETTINGS_GRAPHICS:return MENUPAGE_GRAPHICS_SETTINGS;case RE3_SETTINGS_SOUND:return MENUPAGE_SOUND_SETTINGS;case RE3_SETTINGS_FIRST_PERSON:return MENUPAGE_FIRST_PERSON;case RE3_SETTINGS_OPTIONS:return MENUPAGE_OPTIONS;case RE3_SETTINGS_CONTROLS:return MENUPAGE_CONTROLLER_PC;case RE3_SETTINGS_COLOURS:return MENUPAGE_MULTIPLAYER_MAP;case RE3_SETTINGS_CUTSCENES:return MENUPAGE_MOD_SETTINGS_7;case RE3_SETTINGS_MODLOADER:return MENUPAGE_MOD_SETTINGS_8;case RE3_SETTINGS_MODLIST:return MENUPAGE_MOD_SETTINGS_9;case RE3_SETTINGS_MODDETAIL:return MENUPAGE_MOD_SETTINGS_10;default:if(id>=RE3_SETTINGS_PERFORMANCE && id<=RE3_SETTINGS_PIXEL)return MENUPAGE_MOD_SETTINGS_0+int(id-RE3_SETTINGS_PERFORMANCE);return -1;}}
uint32_t SemanticPage(int page){for(auto id:{RE3_SETTINGS_DISPLAY,RE3_SETTINGS_GRAPHICS,RE3_SETTINGS_SOUND,RE3_SETTINGS_FIRST_PERSON,RE3_SETTINGS_OPTIONS,RE3_SETTINGS_CONTROLS,RE3_SETTINGS_PERFORMANCE,RE3_SETTINGS_QUALITY,RE3_SETTINGS_WORLD,RE3_SETTINGS_POPULATION,RE3_SETTINGS_SHADOWS,RE3_SETTINGS_EFFECTS,RE3_SETTINGS_PIXEL,RE3_SETTINGS_COLOURS,RE3_SETTINGS_CUTSCENES,RE3_SETTINGS_MODLOADER,RE3_SETTINGS_MODLIST,RE3_SETTINGS_MODDETAIL})if(NativePage(id)==page)return id;return RE3_SETTINGS_NONE;}
struct ModEntry {std::string name;int enabled=0,priority=0,restart=0;};
bool SettingsAlias(const std::string& name, const char* role){
 for(const auto& row:ModData::Rows("groups"))
  if(row.size()==3 && row[0]=="setting-alias" && row[1]==role && !_stricmp(name.c_str(),row[2].c_str()))return true;
 return false;
}
int pixelModState=-1;
std::vector<ModEntry> modEntries;std::string modSearch,modSelected;int modFirst=0;uint32 modSearchTime=0,modSearchFrame=0;
template<class T>T ModSymbol(const char* name){
#ifdef _WIN32
 auto module=GetModuleHandleW(L"modloader.asi");return module?reinterpret_cast<T>(GetProcAddress(module,name)):nullptr;
#else
 (void)name;return nullptr;
#endif
}
bool ReadMod(unsigned index,ModEntry& out){
 using Fn=int(*)(unsigned,char*,unsigned,int*,int*,int*);auto f=ModSymbol<Fn>("Re3ModMenuRead");char name[512]{};int e=0,p=0,r=0;
 if(!f || !f(index,name,sizeof(name),&e,&p,&r))return false;out={name,e,p,r};return true;
}
void ScanMods(){
 using Fn=unsigned(*)();auto count=ModSymbol<Fn>("Re3ModMenuCount");modEntries.clear();if(!count)return;
 for(unsigned i=0,n=count();i<n && i<10000;++i){const int index=CollectionModMenu::ListIndex(i);if(index<0)break;ModEntry entry;if(!ReadMod(index,entry))continue;
  auto name=entry.name;std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return char(std::tolower(c));});
  bool match=true;size_t pos=0;while(pos<modSearch.size()){while(pos<modSearch.size() && modSearch[pos]==' ')++pos;auto end=modSearch.find(' ',pos);auto word=modSearch.substr(pos,end==std::string::npos?end:end-pos);if(!word.empty() && name.find(word)==std::string::npos)match=false;if(end==std::string::npos)break;pos=end+1;}
  if(match)modEntries.push_back(std::move(entry));
 }modFirst=re3mod::ModListShift(modFirst,int(modEntries.size()),0);
}
ModEntry* CurrentMod(){for(auto& entry:modEntries)if(entry.name==modSelected)return &entry;return nullptr;}
bool ChangeMod(const ModEntry& entry,int enabled,int priority){using Fn=int(*)(const char*,int,int);auto f=ModSymbol<Fn>("Re3ModMenuChange");return f && f(entry.name.c_str(),enabled,priority)!=0;}
int ModConfig(unsigned id){using Fn=int(*)(unsigned);auto f=ModSymbol<Fn>("Re3ModMenuConfig");return f?f(id):-1;}
bool PixelModEnabled()
{
#ifdef RNC_UNIFIED
 return false;
#else
 if(pixelModState>=0)return pixelModState!=0;
 using Fn=unsigned(*)();
 const auto count=ModSymbol<Fn>("Re3ModMenuCount");
 if(!count)return false;
 pixelModState=0;
 for(unsigned i=0,n=count();i<n;++i){
  ModEntry mod;
  if(ReadMod(i,mod) && SettingsAlias(mod.name,"pixel")){
   pixelModState=mod.enabled && mod.priority>0;
   break;
  }
 }
 return pixelModState!=0;
#endif
}
bool SettingsFrontendActive()
{
 return FrontEndMenuManager.GetIsMenuActive() || FrontEndMenuManager.m_bGameNotLoaded;
}
bool PreviewPixelSetting(uint32_t id){
#ifdef RW_D3D11
 return id==RE3_SETTING_PIXEL_ENABLE || id==RE3_SETTING_PIXEL_BLOOM ||
        id==RE3_SETTING_PIXEL_BLOOM_INTENSITY || id==RE3_SETTING_PIXEL_BLOOM_THRESHOLD ||
        id==RE3_SETTING_PIXEL_BLOOM_RADIUS || id==RE3_SETTING_PIXEL_SKY ||
        id==RE3_SETTING_PIXEL_CLOUDS || id==RE3_SETTING_PIXEL_CLOUD_STYLE ||
        id==RE3_SETTING_PIXEL_CLOUD_QUALITY || id==RE3_SETTING_PIXEL_FOG ||
        id==RE3_SETTING_PIXEL_FOG_DENSITY || id==RE3_SETTING_PIXEL_SUN_GLOW ||
        id==RE3_SETTING_PIXEL_SHADOWS || id==RE3_SETTING_PIXEL_SHADOW_STRENGTH ||
        id==RE3_SETTING_PIXEL_SHADOW_SOFTNESS;
#else
 (void)id;return false;
#endif
}
Re3SettingsFacts Facts(){Re3SettingsFacts f{sizeof(f),0,FrontEndMenuManager.m_bGameNotLoaded?0u:1u,0,FrontEndMenuManager.m_nPrefsMSAALevel};
#ifdef RW_D3D9
 f.features|=RE3_SETTINGS_DX9;
#endif
 if(Pixel() && PixelModEnabled())f.features|=RE3_SETTINGS_HAS_PIXEL;if(re3mod::FirstPerson())f.features|=RE3_SETTINGS_HAS_FIRST_PERSON;
 if(const auto* host=Re3GetModApi(1);!Re3VehicleShapeSuspended() && host && host->service && host->service("gta2k-vehicle-deformation",1))f.features|=RE3_SETTINGS_HAS_DEFORMATION;
 unsigned maximum=RwD3D8EngineGetMaxMultiSamplingLevels();while(maximum>1 && f.msaa_max<16){++f.msaa_max;maximum>>=1;}return f;
}
float Read(void*,uint32_t id){
 if(id>=RE3_SETTING_MOD_MENU && id<=RE3_SETTING_MOD_AUTO)return float(ModConfig(id-RE3_SETTING_MOD_MENU));
 if(id==RE3_SETTING_MOD_ENABLED || id==RE3_SETTING_MOD_PRIORITY){auto* mod=CurrentMod();return mod?float(id==RE3_SETTING_MOD_ENABLED?mod->enabled:mod->priority):0;}
 const auto* c=Campaign();if(!c)return 0;
 if(id>=RE3_SETTING_COLOUR_OBJECTIVE && id<=RE3_SETTING_COLOUR_WORLD_ARROW){const auto* h=Valid(c->hud);return h && h->navigation_setting?float(h->navigation_setting(h->user,id-RE3_SETTING_COLOUR_OBJECTIVE,-1)):0;}
 if(id==RE3_SETTING_MAP_PALETTE){const auto* h=Valid(c->hud);return h && h->palette_setting?float(h->palette_setting(h->user,-1)):0;}
 if(id==RE3_SETTING_COLLECTIBLES)return float(Re3MapSetting(RE3_MAP_COLLECTIBLES));
 if(id==RE3_SETTING_MENU_TABS){const auto* m=Valid(c->menu);return m && m->setting?float(m->setting(m->user,RE3_MENU_TABS)):0;}

 if(id>=RE3_SETTING_PIXEL_ENABLE && id<=RE3_SETTING_PIXEL_SHADOW_SOFTNESS){const auto* p=Pixel();return p && p->setting?p->setting(p->user,id-RE3_SETTING_PIXEL_ENABLE):0;}
 if(id>=RE3_SETTING_FP_RECOIL && id<=RE3_SETTING_FP_Z){const auto* fp=re3mod::FirstPerson();if(!fp)return 0;Re3FpPreferences p{sizeof(p)};fp->preferences(fp->user,&p);switch(id){case RE3_SETTING_FP_RECOIL:return float(p.recoil);case RE3_SETTING_FP_CINEMATIC:return float(p.cinematic);case RE3_SETTING_FP_X:return p.offset.x;case RE3_SETTING_FP_Y:return p.offset.y;default:return p.offset.z;}}
 if(id>=RE3_SETTING_BUILDING_LOD && id<=RE3_SETTING_PED_LOD || id==RE3_SETTING_VEHICLE_SPAWN || id==RE3_SETTING_PED_SPAWN || id==RE3_SETTING_SHADOW_DISTANCE){const auto* s=Valid(c->spatial);if(!s)return 0;Re3DistancePreferences p{sizeof(p)};s->get_preferences(s->user,&p);switch(id){case RE3_SETTING_BUILDING_LOD:return p.building_lod;case RE3_SETTING_VEHICLE_LOD:return p.vehicle_lod;case RE3_SETTING_PED_LOD:return p.ped_lod;case RE3_SETTING_VEHICLE_SPAWN:return p.vehicle_spawn;case RE3_SETTING_PED_SPAWN:return p.ped_spawn;default:return p.shadow;}}
 switch(id){
 case RE3_SETTING_VSYNC:return CMenuManager::m_PrefsVsync;case RE3_SETTING_LIMITER:return CMenuManager::m_PrefsFrameLimiter;case RE3_SETTING_FPS:return float(RsGlobal.maxFPS);
 case RE3_SETTING_SHOW_FPS:{const auto* h=Valid(c->hud);return h?float(h->fps_setting(h->user,-1)):0;}
 case RE3_SETTING_MSAA:return FrontEndMenuManager.m_nPrefsMSAALevel;
 case RE3_SETTING_CUTSCENE_STOPMOTION:return float(Re3SmaaSetting(5));case RE3_SETTING_CUTSCENE_LOGOS:return float(Re3SmaaSetting(3));case RE3_SETTING_CUTSCENE_INK:return float(Re3SmaaSetting(2));case RE3_SETTING_CUTSCENE_BLUR:return float(Re3SmaaSetting(4));
 case RE3_SETTING_SMAA:return float(Re3SmaaSetting(0));case RE3_SETTING_HUD_AA:return float(Re3SmaaSetting(1));case RE3_SETTING_AF:return float(Re3EffectsSetting(RE3_EFFECT_ANISOTROPY));
 case RE3_SETTING_HORIZON:{const auto* e=Valid(c->environment);return e?float(e->horizon_mode(e->user)):0;}
 case RE3_SETTING_PED_DENSITY:return CIniFile::PedNumberMultiplier;case RE3_SETTING_CAR_DENSITY:return CIniFile::CarNumberMultiplier;
 case RE3_SETTING_SHADOW_MODE:return float(Re3ShadowMode());case RE3_SETTING_SHADOW_BUDGET:return float(Re3ShadowBudget());
 case RE3_SETTING_PARTICLES:return float(Re3FireParticleStyle());case RE3_SETTING_TIMECYCLE:{const auto* t=Valid(c->timecycle);return t?float(t->choice(t->user)):0;}
 case RE3_SETTING_PIPELINE:return float(Re3PipelineMode());case RE3_SETTING_DEFORMATION:return Re3VehicleShapeEnabled()?1.f:0.f;
 case RE3_SETTING_FILTER:return float(CPostFX::EffectSwitch);case RE3_SETTING_MOTION_BLUR:return CPostFX::MotionBlurOn?1.f:0.f;
 case RE3_SETTING_GAMEPLAY_BLUR:return float(Re3EffectsSetting(RE3_EFFECT_GAMEPLAY_BLUR));
 case RE3_SETTING_BRIGHTNESS:return float(CMenuManager::m_PrefsBrightness);case RE3_SETTING_WIDESCREEN:return CMenuManager::m_PrefsUseWideScreen;
 case RE3_SETTING_SUBTITLES:return CMenuManager::m_PrefsShowSubtitles;case RE3_SETTING_GPS:return CMenuManager::m_PrefsGPS?1.f:0.f;case RE3_SETTING_BORDERS:return CMenuManager::m_PrefsCutsceneBorders?1.f:0.f;
 case RE3_SETTING_MENU_THEME:case RE3_SETTING_MENU_LOGO:{const auto* m=Valid(c->menu);return m && m->setting?float(m->setting(m->user,id==RE3_SETTING_MENU_THEME?RE3_MENU_COLOURWAY:RE3_MENU_LOGO)):0;}
 case RE3_SETTING_WANTED:{const auto* h=Valid(c->hud);return h && h->wanted_setting?float(h->wanted_setting(h->user,-1)):0;}
 case RE3_SETTING_MENU_MUSIC:{const auto* m=Valid(c->menu_audio);return m && m->selected_track?float(m->selected_track(m->user)):0;}
 case RE3_SETTING_OBJECT_LOD:return CMenuManager::m_PrefsLOD;default:return 0;}
}
uint32_t Write(void*,uint32_t id,float value){const auto* c=Campaign();if(!c || !std::isfinite(value))return 0;const int integer=int(value);
 if(id>=RE3_SETTING_COLOUR_OBJECTIVE && id<=RE3_SETTING_COLOUR_WORLD_ARROW){const auto* h=Valid(c->hud);return h && h->navigation_setting && h->navigation_setting(h->user,id-RE3_SETTING_COLOUR_OBJECTIVE,integer)==integer?1u:0u;}
 if(id==RE3_SETTING_MAP_PALETTE){const auto* h=Valid(c->hud);return h && h->palette_setting && h->palette_setting(h->user,integer)==integer?1u:0u;}
 if(id==RE3_SETTING_COLLECTIBLES)return Re3MapSetSetting(RE3_MAP_COLLECTIBLES,integer)?1u:0u;
 if(id==RE3_SETTING_MENU_TABS){const auto* m=Valid(c->menu);return m && m->set_setting?m->set_setting(m->user,RE3_MENU_TABS,integer):0;}

 if(id>=RE3_SETTING_PIXEL_ENABLE && id<=RE3_SETTING_PIXEL_SHADOW_SOFTNESS){const auto* p=Pixel();if(!p || !p->set_setting || (id==RE3_SETTING_PIXEL_ENABLE && !PreviewPixelSetting(id) && value!=0 && FrontEndMenuManager.m_nPrefsMSAALevel))return 0;const auto changed=p->set_setting(p->user,id-RE3_SETTING_PIXEL_ENABLE,value);if(changed && id!=RE3_SETTING_PIXEL_ENABLE && _wgetenv(L"GTA_COLLECTION_MOD_MENU")){if(auto* f=fopen("collection-pixel-edited","w"))fclose(f);}return changed;}
 if(id>=RE3_SETTING_FP_RECOIL && id<=RE3_SETTING_FP_Z){const auto* fp=re3mod::FirstPerson();if(!fp)return 0;Re3FpPreferences p{sizeof(p)};fp->preferences(fp->user,&p);switch(id){case RE3_SETTING_FP_RECOIL:p.recoil=integer;break;case RE3_SETTING_FP_CINEMATIC:p.cinematic=integer;break;case RE3_SETTING_FP_X:p.offset.x=value;break;case RE3_SETTING_FP_Y:p.offset.y=value;break;default:p.offset.z=value;break;}fp->set_preferences(fp->user,&p);return 1;}
 if(id>=RE3_SETTING_BUILDING_LOD && id<=RE3_SETTING_PED_LOD || id==RE3_SETTING_VEHICLE_SPAWN || id==RE3_SETTING_PED_SPAWN || id==RE3_SETTING_SHADOW_DISTANCE){const auto* s=Valid(c->spatial);if(!s)return 0;Re3DistancePreferences p{sizeof(p)};s->get_preferences(s->user,&p);switch(id){case RE3_SETTING_BUILDING_LOD:p.building_lod=value;break;case RE3_SETTING_VEHICLE_LOD:p.vehicle_lod=value;break;case RE3_SETTING_PED_LOD:p.ped_lod=value;break;case RE3_SETTING_VEHICLE_SPAWN:p.vehicle_spawn=value;break;case RE3_SETTING_PED_SPAWN:p.ped_spawn=value;break;default:p.shadow=value;break;}const auto result=s->set_preferences(s->user,&p);Re3SpatialSync();return result;}
 switch(id){
 case RE3_SETTING_VSYNC:CMenuManager::m_PrefsVsync=CMenuManager::m_PrefsVsyncDisp=int8(integer);return 1;
 case RE3_SETTING_LIMITER:CMenuManager::m_PrefsFrameLimiter=int8(integer);return 1;case RE3_SETTING_FPS:RsGlobal.maxFPS=integer;return 1;
 case RE3_SETTING_SHOW_FPS:{const auto* h=Valid(c->hud);if(!h)return 0;h->fps_setting(h->user,integer);return 1;}
 case RE3_SETTING_MSAA:if(!FrontEndMenuManager.m_bGameNotLoaded || integer<0 || integer>Facts().msaa_max)return 0;FrontEndMenuManager.m_nDisplayMSAALevel=int8(integer);MultiSamplingButtonPress(FEOPTION_ACTION_SELECT);return 1;
 case RE3_SETTING_CUTSCENE_STOPMOTION:return Re3SmaaSetSetting(5,integer);case RE3_SETTING_CUTSCENE_LOGOS:return Re3SmaaSetSetting(3,integer);case RE3_SETTING_CUTSCENE_INK:return Re3SmaaSetSetting(2,integer);case RE3_SETTING_CUTSCENE_BLUR:return Re3SmaaSetSetting(4,integer);
 case RE3_SETTING_SMAA:return Re3SmaaSetSetting(0,integer);case RE3_SETTING_HUD_AA:return Re3SmaaSetSetting(1,integer);case RE3_SETTING_AF:return Re3EffectsSetSetting(RE3_EFFECT_ANISOTROPY,integer);
 case RE3_SETTING_HORIZON:Gta2kHorizonChanged(0,int8(integer));return Read(nullptr,id)==value;
 case RE3_SETTING_PED_DENSITY:{const float before=CIniFile::PedNumberMultiplier;CIniFile::PedNumberMultiplier=value;PedDensityChange(before,value);return 1;}
 case RE3_SETTING_CAR_DENSITY:{const float before=CIniFile::CarNumberMultiplier;CIniFile::CarNumberMultiplier=value;CarDensityChange(before,value);return 1;}
 case RE3_SETTING_SHADOW_MODE:return Re3ShadowSetMode(integer);case RE3_SETTING_SHADOW_BUDGET:return Re3ShadowSetBudget(value);
 case RE3_SETTING_PARTICLES:return Re3FireSelectParticleStyle(integer);case RE3_SETTING_TIMECYCLE:Gta2kTimecycleChanged(0,int8(integer));return Read(nullptr,id)==value;
 case RE3_SETTING_PIPELINE:return Re3PipelineSetMode(integer);case RE3_SETTING_DEFORMATION:Re3VehicleShapeConfigure(value!=0);return Re3VehicleShapeEnabled()==(value!=0);
 case RE3_SETTING_FILTER:if(!Re3EffectsSetSetting(RE3_EFFECT_DEFAULT_FILTER,integer))return 0;CPostFX::EffectSwitch=integer;Re3EffectsBlurReset();return 1;
 case RE3_SETTING_MOTION_BLUR:if(!Re3EffectsSetSetting(RE3_EFFECT_DEFAULT_MOTION,integer))return 0;CPostFX::MotionBlurOn=value!=0;Re3EffectsBlurReset();return 1;
 case RE3_SETTING_GAMEPLAY_BLUR:return Re3EffectsSetSetting(RE3_EFFECT_GAMEPLAY_BLUR,integer);
 case RE3_SETTING_BRIGHTNESS:CMenuManager::m_PrefsBrightness=integer;return 1;case RE3_SETTING_WIDESCREEN:CMenuManager::m_PrefsUseWideScreen=int8(integer);return 1;
 case RE3_SETTING_SUBTITLES:CMenuManager::m_PrefsShowSubtitles=int8(integer);return 1;case RE3_SETTING_GPS:CMenuManager::m_PrefsGPS=value!=0;return 1;case RE3_SETTING_BORDERS:CMenuManager::m_PrefsCutsceneBorders=value!=0;return 1;
 case RE3_SETTING_MENU_THEME:case RE3_SETTING_MENU_LOGO:{const auto* m=Valid(c->menu);if(!m || !m->set_setting || !m->set_setting(m->user,id==RE3_SETTING_MENU_THEME?RE3_MENU_COLOURWAY:RE3_MENU_LOGO,integer))return 0;if(id==RE3_SETTING_MENU_THEME){const auto* f=Valid(c->fonts);if(f && f->theme)f->theme(f->user,integer);}return 1;}
 case RE3_SETTING_WANTED:{const auto* h=Valid(c->hud);return h && h->wanted_setting && h->wanted_setting(h->user,integer)==integer?1u:0u;}
 case RE3_SETTING_MENU_MUSIC:{const auto* m=Valid(c->menu_audio);return m?m->select_track(m->user,integer):0;}
 case RE3_SETTING_VIDEO_MODE_RESET:FrontEndMenuManager.m_nDisplayVideoMode=FrontEndMenuManager.m_nPrefsVideoMode;return 1;
 case RE3_SETTING_OBJECT_LOD:if(!Re3EffectsSetSetting(RE3_EFFECT_RESET_DISTANCES,1))return 0;CMenuManager::m_PrefsLOD=CRenderer::ms_lodDistScale=value;return 1;default:return 0;}
}
void SyncValues();
void Save(void*){SyncValues();FrontEndMenuManager.SaveSettings();}
const Re3SettingsHost host{sizeof(host),nullptr,Read,Write,Save};
using Entry=CMenuScreenCustom::CMenuEntry;
constexpr size_t capacity=256;
struct Binding {uint32_t page=0,index=0;Re3SettingsRow row{};float value=0;std::array<uint16_t,192> label{},text{};};
std::array<Binding,capacity> bindings{};
std::array<CCFODynamic,capacity> dynamicRows;
std::array<CCFOSlider,capacity> sliders;
std::array<std::array<int,NUM_MENUROWS>,MENUPAGES> rowIds{};
bool installed=false;
void SyncValues(){if(installed)for(auto& b:bindings)if(b.row.kind==RE3_SETTING_SLIDER)b.value=Read(nullptr,b.row.setting);}
void Navigate(uint32_t semantic){const auto target=NativePage(semantic);auto& m=FrontEndMenuManager;if(target<0 || target>=MENUPAGES)return;m.ThingsToDoBeforeGoingBack();m.ResetHelperText();m.m_nPrevScreen=m.m_nCurrScreen;m.m_nCurrScreen=target;m.m_nCurrOption=0;m.m_nTotalListRow=GetOptionCount(target);m.m_nSelectedListRow=0;m.m_nFirstVisibleRowOnList=0;m.m_nScrollbarTopMargin=0;m.m_nScreenChangeDelayTimer=CTimer::GetTimeInMillisecondsPauseMode();m.m_nMenuFadeAlpha=0;m.m_nHoverOption=HOVEROPTION_NOT_HOVERING;}
bool Refresh(size_t n){if(n>=capacity)return false;const auto* s=Service();if(!s)return false;auto& b=bindings[n];const auto f=Facts();b.row.size=sizeof(b.row);if(!s->row(s->user,b.page,b.index,&f,&b.row))return false;
 if(PreviewPixelSetting(b.row.setting)){
  b.row.disabled=!(f.features&RE3_SETTINGS_HAS_PIXEL);
  if(b.row.setting==RE3_SETTING_PIXEL_ENABLE)b.row.help=ModData::Caption("pixel-help").c_str();
 }
 if(b.row.setting>=RE3_SETTING_MOD_0 && b.row.setting<=RE3_SETTING_MOD_8){const size_t index=size_t(modFirst+b.row.setting-RE3_SETTING_MOD_0);if(index>=modEntries.size()){b.row.disabled=1;b.row.label="";}else{const auto& mod=modEntries[index];b.row.disabled=mod.restart==2 || !_stricmp(mod.name.c_str(),ModData::MenuOwner("base-provider").c_str());b.row.label=mod.name.c_str();}}
 if(b.row.setting==RE3_SETTING_MOD_ENABLED || b.row.setting==RE3_SETTING_MOD_PRIORITY){
  const auto* m=CurrentMod();
  b.row.disabled=!m || m->restart==2 || !_stricmp(m->name.c_str(),ModData::MenuOwner("base-provider").c_str()) ||
      (m->restart==3 && b.row.setting==RE3_SETTING_MOD_PRIORITY);
 }
 if(b.row.setting==RE3_SETTING_MOD_PLUGINS){b.row.disabled=1;b.row.help=ModData::Caption("campaign-plugins").c_str();}
 return true;}
void Press(size_t n,int8 action){if(action==FEOPTION_ACTION_FOCUSLOSS || !Refresh(n))return;auto& b=bindings[n];if(b.row.disabled)return;const auto id=b.row.setting;
 if(PreviewPixelSetting(id) && b.row.kind==RE3_SETTING_CHOICE){
  float value=Read(nullptr,id)+(action==FEOPTION_ACTION_LEFT?-b.row.step:b.row.step);
  if(value<b.row.minimum)value=b.row.maximum;
  if(value>b.row.maximum)value=b.row.minimum;
  if(Write(nullptr,id,value))Save(nullptr);
  return;
 }
 if(b.row.target==RE3_SETTINGS_MODLIST && action==FEOPTION_ACTION_SELECT){modSearch.clear();modFirst=0;ScanMods();}
 if(id>=RE3_SETTING_MOD_0 && id<=RE3_SETTING_MOD_8){if(action==FEOPTION_ACTION_SELECT){const size_t i=size_t(modFirst+id-RE3_SETTING_MOD_0);if(i<modEntries.size()){modSelected=modEntries[i].name;Navigate(RE3_SETTINGS_MODDETAIL);}}else if(action==FEOPTION_ACTION_LEFT || action==FEOPTION_ACTION_RIGHT)modFirst=re3mod::ModListShift(modFirst,int(modEntries.size()),action==FEOPTION_ACTION_RIGHT?9:-9);return;}
 if(id==RE3_SETTING_MOD_PREV || id==RE3_SETTING_MOD_NEXT){if(action==FEOPTION_ACTION_SELECT || action==FEOPTION_ACTION_LEFT || action==FEOPTION_ACTION_RIGHT){modFirst=re3mod::ModListShift(modFirst,int(modEntries.size()),id==RE3_SETTING_MOD_NEXT?9:-9);}return;}
 if(id==RE3_SETTING_MOD_REFRESH){if(action==FEOPTION_ACTION_SELECT){using Fn=void(*)();auto refresh=ModSymbol<Fn>("Re3ModMenuRefresh");if(refresh)refresh();pixelModState=-1;ScanMods();}return;}
 if(id>=RE3_SETTING_MOD_MENU && id<=RE3_SETTING_MOD_AUTO){using Fn=int(*)(unsigned,int);auto f=ModSymbol<Fn>("Re3ModMenuSetConfig");const auto key=id-RE3_SETTING_MOD_MENU;int value=ModConfig(key);if(f && value>=0){value=id==RE3_SETTING_MOD_LOGSIZE?std::clamp(value+(action==FEOPTION_ACTION_LEFT?-1:1),1,100):!value;f(key,value);}return;}
 if(id==RE3_SETTING_MOD_ENABLED || id==RE3_SETTING_MOD_PRIORITY){
  if(auto* m=CurrentMod()){
   const bool toggle=id==RE3_SETTING_MOD_ENABLED;
   const int enabled=toggle?!m->enabled:m->enabled;
   const int priority=toggle?(enabled && !m->priority?50:m->priority):std::clamp(m->priority+(action==FEOPTION_ACTION_LEFT?-1:1),0,100);
   if(ChangeMod(*m,enabled,priority)){
    CollectionModMenu::ChangeMark(m->name.c_str(), enabled != 0);
    pixelModState=-1;
#ifndef RNC_UNIFIED
    if(!_stricmp(m->name.c_str(),ModData::ResourceBinding("pixel-folder").c_str()))Re3PixelSuspend(!enabled || priority==0);
#endif
    if(!_stricmp(m->name.c_str(),ModData::MenuOwner("deformation").c_str()))Re3VehicleShapeSuspend(!enabled || priority==0);
    ScanMods();
   }
  }
  return;
 }
 const auto* s=Service();const auto f=Facts();if(id==RE3_SETTING_MENU_LOGO && action==FEOPTION_ACTION_SELECT && FrontEndMenuManager.m_bShowMouse){const auto* c=Campaign();const auto* menu=c?Valid(c->menu):nullptr;if(menu && menu->logo_at){const int choice=menu->logo_at(menu->user,FrontEndMenuManager.m_nMousePosX,FrontEndMenuManager.m_nMousePosY);if(choice>=0){s->change(s->user,&host,&f,id,float(choice),0);return;}}}if(b.row.kind==RE3_SETTING_LINK){if(action==FEOPTION_ACTION_SELECT)Navigate(b.row.target);}else if(b.row.kind==RE3_SETTING_DEFAULTS){if(action==FEOPTION_ACTION_SELECT)s->defaults(s->user,&host,&f,b.row.target);}else if(b.row.kind==RE3_SETTING_CHOICE){s->change(s->user,&host,&f,b.row.setting,action==FEOPTION_ACTION_LEFT?-1.f:1.f,1);}}
void Slide(size_t n,float value){if(!Refresh(n))return;auto& b=bindings[n];
 if(PreviewPixelSetting(b.row.setting)){
  if(!b.row.disabled && std::isfinite(value) &&
     Write(nullptr,b.row.setting,std::clamp(value,b.row.minimum,b.row.maximum)))Save(nullptr);
 }else{const auto* s=Service();const auto f=Facts();s->change(s->user,&host,&f,b.row.setting,value,0);}
 b.value=Read(nullptr,b.row.setting);
}
wchar* Draw(size_t n,bool* disabled){if(!Refresh(n))return nil;auto& b=bindings[n];if(disabled)*disabled=b.row.disabled!=0;if(b.row.kind!=RE3_SETTING_CHOICE)return nil;const auto id=b.row.setting;
 if(id>=RE3_SETTING_MOD_REFRESH && id<=RE3_SETTING_MOD_NEXT)return nil;
 if((id>=RE3_SETTING_MOD_MENU && id<=RE3_SETTING_MOD_AUTO) || id==RE3_SETTING_MOD_ENABLED || id==RE3_SETTING_MOD_PRIORITY){char text[32]{};const int value=int(Read(nullptr,id));if(id==RE3_SETTING_MOD_LOGSIZE)std::snprintf(text,sizeof(text),"%d MB",value);else if(id==RE3_SETTING_MOD_PRIORITY)std::snprintf(text,sizeof(text),"%d",value);else std::snprintf(text,sizeof(text),"%s",value?"ON":"OFF");size_t i=0;for(;text[i] && i+1<b.text.size();++i)b.text[i]=uint8_t(text[i]);b.text[i]=0;return reinterpret_cast<wchar*>(b.text.data());}
 const auto* s=Service();if(!s->format(s->user,id,Read(nullptr,id),b.text.data(),uint32_t(b.text.size())))return nil;return reinterpret_cast<wchar*>(b.text.data());}
template<size_t N> void PressThunk(int8 action){Press(N,action);}template<size_t N> void SlideThunk(float,float value){Slide(N,value);}template<size_t N> wchar* DrawThunk(bool* disabled,bool){return Draw(N,disabled);}
template<size_t... N> auto PressFunctions(std::index_sequence<N...>){return std::array<ButtonPressFunc,sizeof...(N)>{PressThunk<N>...};}
template<size_t... N> auto SlideFunctions(std::index_sequence<N...>){return std::array<ChangeFuncFloat,sizeof...(N)>{SlideThunk<N>...};}
template<size_t... N> auto DrawFunctions(std::index_sequence<N...>){return std::array<DrawFunc,sizeof...(N)>{DrawThunk<N>...};}
const auto presses=PressFunctions(std::make_index_sequence<capacity>{});
const auto draws=DrawFunctions(std::make_index_sequence<capacity>{});
const auto changes=SlideFunctions(std::make_index_sequence<capacity>{});
Binding* Current(int page,int row){if(!installed || page<0 || page>=MENUPAGES || row<0 || row>=NUM_MENUROWS)return nullptr;const int id=rowIds[page][row];return id<0?nullptr:&bindings[size_t(id)];}
}
void Re3SettingsPrepare(){
 if(CollectionFeatures::MountedWorld()){
     // Snapshot all native page metadata and callbacks before either frontend changes them.
     static std::array<CMenuScreenCustom,MENUPAGES> base;
     static bool captured=false;
     if(!captured){std::copy_n(aScreens,MENUPAGES,base.begin());captured=true;}
     auto& menu=FrontEndMenuManager;
     const int page=menu.m_nCurrScreen;
     if(CollectionFeatures::GtaMenu()!=CollectionFeatures::GtaMenuRequested() &&
        (page==MENUPAGE_PAUSE_MENU || page==MENUPAGE_START_MENU || !menu.GetIsMenuActive())){
         Re3CampaignMenuArtRelease();
         std::copy(base.begin(),base.end(),aScreens);
         installed=false;
         CollectionFeatures::GtaMenu()=CollectionFeatures::GtaMenuRequested();
         menu.m_nCurrOption=0;
         menu.m_nHoverOption=HOVEROPTION_NOT_HOVERING;
         pixelModState=-1;
         modSelected.clear();modSearch.clear();modFirst=0;
         ScanMods();
     }
 }
 if(!SettingsFrontendActive()){pixelModState=-1;return;}
 const auto* s=Service();if(!s)return;
 static std::array<std::array<Entry,NUM_MENUROWS>,MENUPAGES> original{};static bool captured=false;static uint32_t oldFeatures=0;
 const auto facts=Facts();if(installed && oldFeatures!=facts.features){for(int p=0;p<MENUPAGES;++p)if(p==MENUPAGE_OPTIONS || SemanticPage(p)!=0)std::copy(original[p].begin(),original[p].end(),aScreens[p].m_aEntries);installed=false;}
 if(!installed){
 for(int p=0;p<MENUPAGES;++p){if(!captured)std::copy_n(aScreens[p].m_aEntries,NUM_MENUROWS,original[p].begin());rowIds[p].fill(-1);}captured=true;oldFeatures=facts.features;size_t next=0;
 for(uint32_t id=RE3_SETTINGS_DISPLAY;id<=RE3_SETTINGS_MODLINK;++id){Re3SettingsPageInfo info{sizeof(info)};if(!s->page(s->user,id,&facts,&info))continue;const int native=NativePage(id);if(native<0 || info.count>NUM_MENUROWS || next+info.count>capacity)continue;auto& screen=aScreens[native];std::fill_n(screen.m_aEntries,NUM_MENUROWS,Entry{});
  if(info.title && std::strlen(info.title)<sizeof(screen.m_ScreenName)){std::memset(screen.m_ScreenName,0,sizeof(screen.m_ScreenName));std::strcpy(screen.m_ScreenName,info.title);}const int parent=NativePage(info.parent);screen.m_PreviousPage[0]=screen.m_PreviousPage[1]=parent;screen.layout=nil;
  // Device configuration keeps its native cancel-on-leave primitive after moving pages.
  if(id==RE3_SETTINGS_QUALITY)screen.returnPrevPageFunc=GraphicsGoBack;
  int out=0;for(uint32_t r=0;r<info.count;++r){Re3SettingsRow desc{sizeof(desc)};if(!s->row(s->user,id,r,&facts,&desc) || !desc.key || std::strlen(desc.key)>7)continue;Entry entry{};
   if(desc.kind==RE3_SETTING_NATIVE){const int source=NativePage(desc.source_page);bool found=false;if(source>=0)for(const auto& e:original[source])if(e.m_Action && !std::strcmp(e.m_EntryName,desc.key)){entry=e;found=true;break;}if(!found)continue;}
   auto& b=bindings[next];b.page=id;b.index=r;b.row=desc;b.value=Read(nullptr,desc.setting);std::strcpy(entry.m_EntryName,desc.key);
   if(desc.kind==RE3_SETTING_SLIDER){sliders[next]=CCFOSlider(&b.value,nil,nil,desc.minimum,desc.maximum,changes[next]);entry.m_Action=MENUACTION_CFO_SLIDER;entry.m_CFO=&sliders[next];
    // Retain native INI metadata for native slider values moved into a module page.
    const int source=NativePage(desc.source_page);if(source>=0)for(const auto& old:original[source])if(old.m_Action==MENUACTION_CFO_SLIDER && old.m_CFOSlider && !std::strcmp(old.m_EntryName,desc.key)){sliders[next].value=old.m_CFOSlider->value;sliders[next].saveCat=old.m_CFOSlider->saveCat;sliders[next].save=old.m_CFOSlider->save;break;}
   }
   else if(desc.kind!=RE3_SETTING_NATIVE){dynamicRows[next]=CCFODynamic(nil,nil,nil,draws[next],presses[next]);entry.m_Action=MENUACTION_CFO_DYNAMIC;entry.m_CFO=&dynamicRows[next];}
   rowIds[native][out]=int(next++);screen.m_aEntries[out++]=entry;
  }
 }
 auto& options=aScreens[MENUPAGE_OPTIONS];
 for(int i=0;i<NUM_MENUROWS;++i){auto& row=options.m_aEntries[i];if(row.m_Action==MENUACTION_CHANGEMENU && !strcmp(row.m_EntryName,"ML_FEO")){
     for(int j=i;j<NUM_MENUROWS-1;++j){options.m_aEntries[j]=options.m_aEntries[j+1];rowIds[MENUPAGE_OPTIONS][j]=rowIds[MENUPAGE_OPTIONS][j+1];}
     options.m_aEntries[NUM_MENUROWS-1]={};rowIds[MENUPAGE_OPTIONS][NUM_MENUROWS-1]=-1;break;
 }}
 // Insert the original Mod Loader entry directly before Options' Back row.
 if(ModConfig(0)==1 && next<capacity){auto& screen=aScreens[MENUPAGE_OPTIONS];int back=-1,free=-1;
  for(int i=0;i<NUM_MENUROWS;++i){if(!std::strcmp(screen.m_aEntries[i].m_EntryName,"FEDS_TB"))back=i;if(!screen.m_aEntries[i].m_Action && free<0)free=i;}
  if(back>=0 && free>back){for(int i=free;i>back;--i){screen.m_aEntries[i]=screen.m_aEntries[i-1];rowIds[MENUPAGE_OPTIONS][i]=rowIds[MENUPAGE_OPTIONS][i-1];}
   Re3SettingsRow desc{sizeof(desc)};if(s->row(s->user,RE3_SETTINGS_MODLINK,0,&facts,&desc)){auto& b=bindings[next];b.page=RE3_SETTINGS_MODLINK;b.index=0;b.row=desc;
    Entry entry{};std::strcpy(entry.m_EntryName,desc.key);dynamicRows[next]=CCFODynamic(nil,nil,nil,draws[next],presses[next]);entry.m_Action=MENUACTION_CFO_DYNAMIC;entry.m_CFO=&dynamicRows[next];screen.m_aEntries[back]=entry;rowIds[MENUPAGE_OPTIONS][back]=int(next++);}}
 }
 installed=true;
 }
 if(FrontEndMenuManager.m_nCurrScreen==MENUPAGE_MOD_SETTINGS_9 && modSearchFrame!=CTimer::GetFrameCounter()){
  modSearchFrame=CTimer::GetFrameCounter();const auto now=CTimer::GetTimeInMillisecondsPauseMode();if(now-modSearchTime>2000 && !modSearch.empty()){modSearch.clear();ScanMods();}
  auto* pad=CPad::GetPad(0);bool changed=false;if(pad){if(pad->GetBackspaceJustDown() && !modSearch.empty()){modSearch.pop_back();changed=true;}
   for(int ch='A';ch<='Z';++ch)if(pad->GetCharJustDown(ch) && modSearch.size()<80){modSearch+=char(ch-'A'+'a');changed=true;}
   for(int ch='0';ch<='9';++ch)if(pad->GetCharJustDown(ch) && modSearch.size()<80){modSearch+=char(ch);changed=true;}
   if(pad->GetCharJustDown(' ') && modSearch.size()<80){modSearch+=' ';changed=true;}}
  if(changed){modSearchTime=now;modFirst=0;ScanMods();}
 }
 const int page=FrontEndMenuManager.m_nCurrScreen;if(page<0 || page>=MENUPAGES)return;for(int row=0;row<NUM_MENUROWS;++row)if(auto* b=Current(page,row)){if(b->row.kind==RE3_SETTING_SLIDER)b->value=Read(nullptr,b->row.setting);}
}
namespace {
void ApplySettingsScroll(CMenuManager& menu,int first,int visible,int total){
 menu.m_nFirstVisibleRowOnList=first;
 // Only custom settings pages pin their last action outside the viewport.
 menu.m_nCurrOption=Re3SettingsPageActive()
  ? re3settings::KeepRowVisible(menu.m_nCurrOption,first,visible,total)
  : std::clamp(int(menu.m_nCurrOption),first,std::min(total,first+visible)-1);
 menu.m_nSelectedListRow=menu.m_nCurrOption;
 menu.m_nScrollbarTopMargin=total>0?int(re3settings::ScrollBarHeight/float(total)*float(first)):0;
}
}
bool NativeListScreen(int screen){
 if(screen==MENUPAGE_MULTIPLAYER_FIND_GAME || screen==MENUPAGE_SKIN_SELECT)return true;
#ifdef EX_CONTROL
 return screen==MENUPAGE_PC_FOOT_CONTROLS || screen==MENUPAGE_PC_VEHICLE_CONTROLS;
#else
 return screen==MENUPAGE_KEYBOARD_CONTROLS;
#endif
}
float ScrollMenuX(float ref){
 if(Re3CampaignMenuLayoutActive())return Re3CampaignMenuX(ref);
 return re3settings::CenteredMenuX(ref,float(SCREEN_WIDTH),float(SCREEN_HEIGHT));
}
float ScrollMenuY(float ref){
 if(Re3CampaignMenuLayoutActive())return Re3CampaignMenuY(ref);
 return re3settings::CenteredMenuY(ref,float(SCREEN_HEIGHT));
}
bool Re3SettingsScrollInput(CMenuManager& menu){
 static bool dragging=false;static float grab=0;
 const bool settings=Re3SettingsPageActive();
 if(menu.m_nCurrScreen==MENUPAGE_MOD_SETTINGS_9 || (!settings && NativeListScreen(menu.m_nCurrScreen))){dragging=false;return false;}
 auto* pad=CPad::GetPad(0);if(!pad)return false;
 const int visible=std::max(1,Re3SettingsVisibleRows(12));
 const int total=GetOptionCount(menu.m_nCurrScreen);
 menu.m_nTotalListRow=total;
 const int maximum=re3settings::ScrollMaximum(total,visible);
 if(!maximum){dragging=false;menu.m_nFirstVisibleRowOnList=0;return false;}
 menu.m_nFirstVisibleRowOnList=re3settings::ScrollShift(menu.m_nFirstVisibleRowOnList,total,visible,0);
 const float step=Re3SettingsRowStep(34);
 const float left=ScrollMenuX(re3settings::ScrollLeft);
 const float right=ScrollMenuX(re3settings::ScrollRight);
 const float top=ScrollMenuY(re3settings::ScrollTop);
 const float bottom=settings?ScrollMenuY(re3settings::ScrollBottom(visible,step)):(Re3CampaignMenuLayoutActive()?Re3CampaignMenuY(480.f-125.f):re3settings::NativeScrollBottom(float(SCREEN_HEIGHT)));
 const float track=std::max(1.f,bottom-top),thumb=track*std::min(1.f,float(visible)/float(total));
 const float travel=std::max(1.f,track-thumb);
 const float thumbTop=top+travel*float(menu.m_nFirstVisibleRowOnList)/float(maximum);
 const bool over=menu.m_nMousePosX>=left && menu.m_nMousePosX<=right && menu.m_nMousePosY>=top && menu.m_nMousePosY<=bottom;
 if(!pad->GetLeftMouse())dragging=false;
 if(pad->GetLeftMouseJustDown() && over){
  menu.m_bShowMouse=true;menu.m_nHoverOption=HOVEROPTION_NOT_HOVERING;
  if(menu.m_nMousePosY<thumbTop)ApplySettingsScroll(menu,re3settings::ScrollShift(menu.m_nFirstVisibleRowOnList,total,visible,-visible),visible,total);
  else if(menu.m_nMousePosY>=thumbTop+thumb)ApplySettingsScroll(menu,re3settings::ScrollShift(menu.m_nFirstVisibleRowOnList,total,visible,visible),visible,total);
  else{dragging=true;grab=float(menu.m_nMousePosY)-thumbTop;}
  return true;
 }
 if(dragging){
  menu.m_nHoverOption=HOVEROPTION_NOT_HOVERING;
  if(pad->GetLeftMouse()){
   ApplySettingsScroll(menu,re3settings::ScrollFromFraction(total,visible,(float(menu.m_nMousePosY)-top-grab)/travel),visible,total);
   return true;
  }
  dragging=false;return true;
 }
 int delta=0;
 if(pad->GetMouseWheelUp())delta=-1;
 else if(pad->GetMouseWheelDown())delta=1;
 if(delta){
  ApplySettingsScroll(menu,re3settings::ScrollShift(menu.m_nFirstVisibleRowOnList,total,visible,delta),visible,total);
  menu.m_bShowMouse=true;return true;
 }
 return false;
}
bool Re3ModListInput(CMenuManager& menu){
 static bool dragging=false;if(menu.m_nCurrScreen!=MENUPAGE_MOD_SETTINGS_9){dragging=false;return false;}
 auto* pad=CPad::GetPad(0);if(!pad)return false;const int count=int(modEntries.size()),maximum=re3mod::ModListMaximum(count);
 const float left=ScrollMenuX(626),right=ScrollMenuX(640),top=ScrollMenuY(64),bottom=ScrollMenuY(262);
 const float track=bottom-top,thumb=count>0?track*(std::min)(1.f,float(re3mod::ModListVisible)/count):track;
 if(maximum && pad->GetLeftMouseJustDown() && menu.m_nMousePosX>=left && menu.m_nMousePosX<=right && menu.m_nMousePosY>=top && menu.m_nMousePosY<=bottom)dragging=true;
 if(dragging){menu.m_nHoverOption=HOVEROPTION_NOT_HOVERING;if(pad->GetLeftMouse()){modFirst=re3mod::ModListFromFraction(count,(menu.m_nMousePosY-top-thumb*.5f)/(track-thumb));return true;}dragging=false;return true;}
 int delta=0;if(pad->GetMouseWheelUp())delta=-1;else if(pad->GetMouseWheelDown())delta=1;
 else if(pad->GetPageUpJustDown())delta=-re3mod::ModListVisible;else if(pad->GetPageDownJustDown())delta=re3mod::ModListVisible;
 if(delta){modFirst=re3mod::ModListShift(modFirst,count,delta);return true;}
 const bool down=pad->GetDownJustDown() || pad->GetDPadDownJustDown() || pad->GetAnaloguePadDown();
 const bool up=pad->GetUpJustDown() || pad->GetDPadUpJustDown() || pad->GetAnaloguePadUp();
 if((down && menu.m_nCurrOption==8 && modFirst<maximum) || (up && menu.m_nCurrOption==0 && modFirst>0)){
  modFirst=re3mod::ModListShift(modFirst,count,down?1:-1);menu.m_bShowMouse=false;return true;
 }
 return false;
}
namespace {
bool CurrentSettingsPageFor(int screen,Re3SettingsPageInfo& info)
{
 if(!SettingsFrontendActive())return false;
 const auto page=SemanticPage(screen);
 if(page==RE3_SETTINGS_NONE)return false;
 const auto* settings=Service();
 if(!settings)return false;
 const auto facts=Facts();
 return settings->page(settings->user,page,&facts,&info)!=0;
}
bool CurrentSettingsPage(Re3SettingsPageInfo& info)
{
 return CurrentSettingsPageFor(FrontEndMenuManager.m_nCurrScreen,info);
}
int VisibleRowsFor(int screen,int fallback)
{
 Re3SettingsPageInfo info{sizeof(info)};
 return CurrentSettingsPageFor(screen,info) && info.visible_rows>0 && info.visible_rows<=NUM_MENUROWS?int(info.visible_rows):fallback;
}
}
bool Re3SettingsPageActive(){Re3SettingsPageInfo info{sizeof(info)};return CurrentSettingsPage(info);}
int Re3SettingsVisibleRowsFor(int screen,int fallback){return VisibleRowsFor(screen,fallback);}
int Re3SettingsVisibleRows(int fallback){return Re3SettingsVisibleRowsFor(FrontEndMenuManager.m_nCurrScreen,fallback);}
float Re3SettingsRowStep(float fallback){Re3SettingsPageInfo info{sizeof(info)};return CurrentSettingsPage(info) && std::isfinite(info.row_step) && info.row_step>0?info.row_step:fallback;}
void Re3SettingsRowText(CMenuManager& menu,int row,unsigned short*& label,unsigned short*& value,bool& disabled){auto* b=Current(menu.m_nCurrScreen,row);if(!b)return;Refresh(size_t(b-bindings.data()));disabled=disabled || b->row.disabled!=0;
 if((menu.m_PrefsLanguage==CMenuManager::LANGUAGE_AMERICAN || b->page==RE3_SETTINGS_MODLIST) && b->row.label){size_t n=0;for(;b->row.label[n] && n+1<b->label.size();++n)b->label[n]=uint8_t(b->row.label[n]);b->label[n]=0;label=b->label.data();}
 if(b->row.kind==RE3_SETTING_SLIDER){const auto* s=Service();if(s && s->format(s->user,b->row.setting,b->value,b->text.data(),uint32_t(b->text.size())))value=b->text.data();}
}
bool Re3SettingsModRowOff(CMenuManager& menu,int row){
 const auto* binding=Current(menu.m_nCurrScreen,row);
 if(!binding || binding->page!=RE3_SETTINGS_MODLIST)return false;
 const auto setting=binding->row.setting;
 if(setting<RE3_SETTING_MOD_0 || setting>RE3_SETTING_MOD_8)return false;
 const auto index=size_t(modFirst+setting-RE3_SETTING_MOD_0);
 return index<modEntries.size() && !modEntries[index].enabled;
}
void Re3SettingsNativeDefaults(){const auto* s=Service();if(!s || !s->default_value)return;auto get=[&](uint32_t id,float native){return s->default_value(s->user,id,native);};
 CMenuManager::m_PrefsVsync=CMenuManager::m_PrefsVsyncDisp=int8(get(RE3_SETTING_VSYNC,CMenuManager::m_PrefsVsync));CMenuManager::m_PrefsFrameLimiter=int8(get(RE3_SETTING_LIMITER,CMenuManager::m_PrefsFrameLimiter));RsGlobal.maxFPS=int(get(RE3_SETTING_FPS,float(RsGlobal.maxFPS)));
 CIniFile::PedNumberMultiplier=get(RE3_SETTING_PED_DENSITY,CIniFile::PedNumberMultiplier);CIniFile::CarNumberMultiplier=get(RE3_SETTING_CAR_DENSITY,CIniFile::CarNumberMultiplier);
 FrontEndMenuManager.m_nPrefsMSAALevel=FrontEndMenuManager.m_nDisplayMSAALevel=int8(get(RE3_SETTING_MSAA,float(FrontEndMenuManager.m_nPrefsMSAALevel)));
}
float Re3SettingsBrightness(float native){const auto* s=Service();return s && s->brightness?s->brightness(s->user,native):1.f;}
void Re3SettingsHelp(const Re3MenuFrame& frame,const Re3MenuHost* canvas){auto* b=Current(FrontEndMenuManager.m_nCurrScreen,FrontEndMenuManager.m_nCurrOption);const auto* s=Service();if(b && s && s->draw_help && FrontEndMenuManager.m_nHelperTextMsgId==0){auto row=b->row;std::string help;
 if(b->page==RE3_SETTINGS_MODLIST){help=modSearch.empty()?ModData::Caption("switch-help"):ModData::Caption("search")+" "+modSearch;const int n = int(b->row.setting) - int(RE3_SETTING_MOD_0) + modFirst;if(b->row.setting>=RE3_SETTING_MOD_0 && b->row.setting<=RE3_SETTING_MOD_8 && n>=0 && n<int(modEntries.size())) {const char* hint = CollectionModMenu::DependencyHint(modEntries[n].name.c_str());if(std::string(hint).rfind(ModData::Caption("requires")+" ",0)==0)help=hint;}row.help=help.c_str();}
 else if(b->page==RE3_SETTINGS_MODDETAIL){if(const auto* m=CurrentMod()){help=m->name+" - "+(!_stricmp(m->name.c_str(),ModData::MenuOwner("deformation").c_str())?ModData::Caption("deformation-help"):m->restart==2?ModData::Caption("campaign-help"):m->restart?ModData::Caption("restart-help"):ModData::Caption("profile-help"));if(m->restart==3)help=CollectionModMenu::DependencyHint(m->name.c_str());if(SettingsAlias(m->name,"city"))help=ModData::Caption("city");row.help=help.c_str();}}
 s->draw_help(s->user,canvas,&frame,&row);}
 if(canvas && canvas->rectangle && FrontEndMenuManager.m_nCurrScreen==MENUPAGE_MOD_SETTINGS_9 && modEntries.size()>re3mod::ModListVisible){
  const float left=ScrollMenuX(628),right=ScrollMenuX(638),top=ScrollMenuY(64),bottom=ScrollMenuY(262),height=bottom-top;
  const float thumb=height*float(re3mod::ModListVisible)/float(modEntries.size());const int maximum=re3mod::ModListMaximum(int(modEntries.size()));
  const float pos=top+(height-thumb)*float(modFirst)/float(maximum);
  const Re3MenuQuad track{left,top,right,bottom,0,0,1,1,{75,75,75,200}},handle{left,pos,right,pos+thumb,0,0,1,1,{180,28,33,255}};
  canvas->rectangle(canvas->user,&track);canvas->rectangle(canvas->user,&handle);
 }else if(canvas && canvas->rectangle && Re3SettingsPageActive()){
  const int visible=std::max(1,Re3SettingsVisibleRows(12)),total=GetOptionCount(FrontEndMenuManager.m_nCurrScreen),maximum=re3settings::ScrollMaximum(total,visible);
  if(maximum){
   const float step=Re3SettingsRowStep(34);
   const float left=ScrollMenuX(628),right=ScrollMenuX(638),top=ScrollMenuY(re3settings::ScrollTop),bottom=ScrollMenuY(re3settings::ScrollBottom(visible,step)),height=bottom-top;
   const float thumb=height*std::min(1.f,float(visible)/float(total));
   const int first=re3settings::ScrollShift(FrontEndMenuManager.m_nFirstVisibleRowOnList,total,visible,0);
   const float pos=top+(height-thumb)*float(first)/float(maximum);
   const Re3MenuQuad track{left,top,right,bottom,0,0,1,1,{75,75,75,200}},handle{left,pos,right,pos+thumb,0,0,1,1,{180,28,33,255}};
   canvas->rectangle(canvas->user,&track);canvas->rectangle(canvas->user,&handle);
  }
 }}
const uint16_t* Re3SettingsPageTitle(){
 if(FrontEndMenuManager.m_nCurrScreen!=MENUPAGE_MOD_SETTINGS_10 || modSelected.empty())return nullptr;
 static std::array<uint16_t,192> text{};size_t i=0;for(;i<modSelected.size() && i+1<text.size();++i)text[i]=uint8_t(modSelected[i]);text[i]=0;return text.data();
}

float Re3SettingsTrack(float original,unsigned member){Re3SettingsPageInfo info{sizeof(info)};if(!CurrentSettingsPage(info))return original;return member==0?info.slider_offset:info.slider_height;}
