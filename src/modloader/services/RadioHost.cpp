#include "common.h"
#include "RadioHost.h"
#include "RadioService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "MenuHost.h"
#include "MenuPresentationHost.h"
#include "Frontend.h"
#include "sampman.h"
#include "audio_enums.h"
#include "Font.h"
#include "main.h"
#include "CampaignRadioDial.h"
#include "FileMgr.h"
#include "ModelIndices.h"
#include "Stats.h"
#include <cstring>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <string>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3RadioService* Service(){const auto* api=Re3GetModApi(1);if(!api)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(api->service("gta2k-campaign",1));if(!c || c->size<RE3_CAMPAIGN_BYTES_THROUGH(radio) || !c->radio)return nullptr;return c->radio->size>=sizeof(Re3RadioService) && c->radio->version==1?c->radio:nullptr;}

struct CutBroadcasts {
 std::array<std::array<std::string, 3>, 2> paths;
 bool ready = true;
 std::atomic<bool> enabled{false};
 CutBroadcasts() {
  const auto root=std::filesystem::path(CFileMgr::GetRootDirName())/"collection-cut-radio";
  const char* names[]={"head.wav","class.wav","lips.wav"};
  for(unsigned side=0;side<2;++side) for(unsigned i=0;i<3;++i) {
   const auto path=root/(side?"on":"off")/names[i];
   std::error_code error;
   if(!std::filesystem::is_regular_file(path,error))ready=false;
   paths[side][i]=path.u8string();
  }
  const char* active=std::getenv("GTA_COLLECTION_ACTIVE");
  enabled.store(active && std::strstr(active,"|valkyrie-cut-radio|"));
 }
};
CutBroadcasts& CutFiles(){static CutBroadcasts files;return files;}

struct DialFiles {
 std::array<std::string,8> paths;
 unsigned installed = 0;
 std::atomic<unsigned> enabled{0};
 explicit DialFiles(const char* root) {
  const auto directory = std::filesystem::path(root) / "modloader/valkyrie-campaign-radio/audio";
  for (size_t i=0;i<paths.size();++i) {
   const char* extension=(i==gta2k::Lips106 || i==gta2k::GameRadio) ? ".wav" : ".mp3";
   const auto name=std::string(gta2k::CampaignRadioAssets[i])+extension;
   auto file=directory/name;
   std::error_code error;
   if (std::filesystem::file_size(file,error)>0 && !error) {
    enabled.fetch_or(1u << i);
   } else {
    file=std::filesystem::path(root)/"collection-radio"/name;
    if (std::filesystem::file_size(file,error)==0 || error) continue;
   }
   installed |= 1u << i;
   paths[i]=file.u8string();
  }
 }
};

DialFiles* Files() {
 const auto* root=CFileMgr::GetRootDirName();
 if(!*root)return nullptr;
 static DialFiles files(root);
 return files.installed ? &files : nullptr;
}

gta2k::AvailableRadioStations Stations() {
 const int unlocked = gta2k::CampaignMusicCount(CStats::IndustrialPassed!=0,CStats::CommercialPassed!=0);
 const auto* files = Files();
 return {unlocked, files ? files->enabled.load() : 0u};
}

bool DrawDial(CMenuManager& menu,float y) {
 const auto* canvas=Re3MenuCanvas();
 if(!canvas || !canvas->native_text)return false;
 const auto stations=Stations();
 menu.m_PrefsRadioStation=Re3CampaignValidRadioStation(menu.m_PrefsRadioStation,gta2k::Lips106);
 const float width=SCREEN_WIDTH*.47f/3.f;
 const float top=SCREEN_HEIGHT*y/480.f;
 const float height=SCREEN_HEIGHT*19.f/480.f;
 for(int i=0;i<stations.count;++i) {
  const int station=stations.order[i];
  const float left=SCREEN_WIDTH*.50f+width*(i%3), rowY=top+height*(i/3);
  const bool hot=menu.m_nMousePosX>=left && menu.m_nMousePosX<left+width &&
                 menu.m_nMousePosY>=rowY && menu.m_nMousePosY<rowY+height;
  const auto* name=station==RADIO_OFF ? u"Radio Off" : gta2k::CampaignRadioNames[station];
  const bool selected=station==menu.m_PrefsRadioStation;
  const Re3MenuText label{sizeof(label),reinterpret_cast<const uint16_t*>(name),
     left+width*.5f,rowY,width*.92f,SCREEN_WIDTH*.68f/640.f,SCREEN_HEIGHT*.85f/480.f,
     1,{255,uint8_t(selected||hot?255:210),uint8_t(selected||hot?80:210),255}};
  canvas->native_text(canvas->user,&label);
  if(hot)menu.m_nHoverOption=station==RADIO_OFF ? HOVEROPTION_MOD_RADIO0 : HOVEROPTION_RADIO_0+station;
 }
 return true;
}
}
bool Re3CampaignSetStation(const char* id,bool enabled) {
 if(std::strcmp(id,"valkyrie-cut-radio")==0){
  auto& files=CutFiles();
  if(!files.ready)return false;
  files.enabled.store(enabled);
  return true;
 }
 static constexpr const char* ids[]={"g2k-station-liberty-fm","g2k-station-soul","g2k-station-country",
     "g2k-station-orbit","g2k-station-lips","g2k-station-game","g2k-station-msx","valkyrie-campaign-radio"};
 for(unsigned i=0;i<gta2k::CampaignRadioAssets.size();++i) if(std::strcmp(id,ids[i])==0) {
  auto* files=Files();
  const unsigned bit=1u<<i;
  if(!files || !(files->installed & bit))return false;
  if(enabled)files->enabled.fetch_or(bit);
  else files->enabled.fetch_and(~bit);
  return true;
 }
 return false;
}
bool Re3CampaignRadioDialActive(){const auto* f=Files();return f && f->enabled.load()!=0;}
const char* Re3CampaignDialAudioFileForStation(int station){
 const auto* files=Files();
 return files && station>=0 && station<8 && (files->enabled.load() & (1u<<station)) ? files->paths[station].c_str() : nullptr;
}
const char* Re3CampaignCutBroadcast(const char* filename){
 if(!*CFileMgr::GetRootDirName())return nullptr;
 const char* leaf=nullptr;
 if(_strnicmp(filename,"AUDIO\\MUSIC\\",12)==0)leaf=filename+12;
 else if(_strnicmp(filename,"AUDIO\\",6)==0 || _strnicmp(filename,"AUDIO/",6)==0)leaf=filename+6;
 if(!leaf)return nullptr;
 const char* ext=std::strrchr(leaf,'.');
 if(!ext || (_stricmp(ext,".vb") && _stricmp(ext,".wav") && _stricmp(ext,".opus") && _stricmp(ext,".mp3")))return nullptr;
 constexpr const char* stems[]={"head","class","lips"};
 for(unsigned i=0;i<3;++i) if(size_t(ext-leaf)==std::strlen(stems[i]) && !_strnicmp(leaf,stems[i],ext-leaf)){
  auto& files=CutFiles();
  return files.ready ? files.paths[files.enabled.load()?1:0][i].c_str() : nullptr;
 }
 return nullptr;
}
const char* Re3CampaignDialAudioFile(const char* filename){
 if(!Re3CampaignRadioDialActive())return nullptr;
 // The audio path table supplies bare AUDIO paths. Do not intercept an
 // arbitrary file from the user's MP3 folder just because its name matches.
 const char* leaf = nullptr;
 if(_strnicmp(filename,"AUDIO\\MUSIC\\",12)==0)leaf=filename+12;
 else if(_strnicmp(filename,"AUDIO\\",6)==0 || _strnicmp(filename,"AUDIO/",6)==0)leaf=filename+6;
 if(!leaf)return nullptr;
 constexpr const char* stems[]={"HEAD","CLASS","KJAH","RISE","LIPS","GAME","MSX","FLASH"};
 const auto* ext=std::strrchr(leaf,'.');
 if(!ext || (_stricmp(ext,".wav") && _stricmp(ext,".vb") && _stricmp(ext,".mp3") && _stricmp(ext,".opus")))return nullptr;
 for(int i=0;i<8;++i)
  if(size_t(ext-leaf)==std::strlen(stems[i]) && !_strnicmp(leaf,stems[i],ext-leaf))
   return Re3CampaignDialAudioFileForStation(i);
 return nullptr;
}
const unsigned short* Re3CampaignDialName(int station){
 return Re3CampaignDialAudioFileForStation(station)
   ? reinterpret_cast<const unsigned short*>(gta2k::CampaignRadioNames[station]) : nullptr;
}
int Re3CampaignValidRadioStation(int station,int fallback){
 if(!Re3CampaignRadioDialActive() || station==RADIO_OFF)return station;
 const auto stations=Stations();
 if(stations.Index(station)>=0)return station;
 return stations.Index(fallback)>=0 ? fallback : stations.order[0];
}
int Re3CampaignVehicleRadioPreset(int model){
 switch(model){
 case MI_STINGER: case MI_INFERNUS: case MI_CHEETAH: case MI_BANSHEE:
 case MI_STALLION: case MI_BFINJECT: case MI_YAKUZA: case MI_SPEEDER:
  return gta2k::OrbitFM;
 case MI_LANDSTAL: case MI_LINERUN: case MI_PATRIOT: case MI_TRASH:
 case MI_PONY: case MI_MULE: case MI_BOBCAT: case MI_SECURICA: case MI_BELLYUP:
 case MI_MRWONGS: case MI_COLUMB: case MI_REEFER: case MI_FLATBED: case MI_YANKEE:
  return gta2k::CountryWestern;
 case MI_TAXI: case MI_CABBIE: case MI_BORGNINE: case MI_STRETCH: case MI_ESPERANT:
  return gta2k::LibertySoulFM;
 case MI_IDAHO: case MI_PEREN: case MI_YARDIE: case MI_DIABLOS: case MI_HOODS:
  return gta2k::GameRadio;
 case MI_MANANA: case MI_BLISTA: case MI_MRWHOOP: case MI_CORPSE: case MI_PANLANT:
  return gta2k::Lips106;
 default:
  return gta2k::LibertyFM;
 }
}
bool Re3CampaignRadioAvailable(){const auto* s=Service();return s && s->campaign_file && s->campaign_file(s->user) && SampleManager.GetStreamedFileLength(STREAMED_SOUND_MOD_RADIO0)>0;}
int Re3CampaignNextRadioStation(int station,int delta,bool users){if(Re3CampaignRadioDialActive())return Stations().Cycle(station,delta);
 const auto* s=Service();if(s && s->next_station)return s->next_station(s->user,station,delta,users,Re3CampaignRadioAvailable());
 const int count=users?11:10;int index=station==RADIO_OFF?count-1:station;index=(index+delta%count+count)%count;return index==count-1?RADIO_OFF:index;}
int Re3CampaignRadioStream(int station){return station==MOD_RADIO0?STREAMED_SOUND_MOD_RADIO0:station;}
int Re3CampaignRadioStation(int stream){if(stream==STREAMED_SOUND_MOD_RADIO0)return MOD_RADIO0;if(stream==STREAMED_SOUND_CITY_AMBIENT || stream==STREAMED_SOUND_WATER_AMBIENT)return RADIO_OFF;return stream;}
bool Re3CampaignIsRadioStream(int stream){return (stream>=HEAD_RADIO && stream<NUM_RADIOS) || (Service() && stream==STREAMED_SOUND_MOD_RADIO0);}
const unsigned short* Re3CampaignRadioName(){const auto* s=Service();const auto* name=s && s->station_name?s->station_name(s->user,MOD_RADIO0):nullptr;static const unsigned short empty[]={0};return name?name:empty;}
const char* Re3CampaignRadioFile(){const auto* s=Service();return s && s->campaign_file?s->campaign_file(s->user):nullptr;}
bool Re3CampaignRadioRow(CMenuManager& menu,float y){
 if(Re3CampaignRadioDialActive())return DrawDial(menu,y);
 const auto* s=Service();if(!s || !s->draw_row || !Re3CampaignMenuLayoutActive())return false;
 const Re3RadioRow row{sizeof(row),SampleManager.IsMP3RadioChannelAvailable()?1u:0u,Re3CampaignRadioAvailable()?1u:0u,menu.m_PrefsRadioStation,float(SCREEN_WIDTH),float(SCREEN_HEIGHT),y,float(menu.m_nMousePosX),float(menu.m_nMousePosY)};
 CFont::DrawFonts();RwUInt32 alpha=0,src=0,dst=0,filter=0,address=0;RwRaster* raster=nullptr;
 RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE,&alpha);RwRenderStateGet(rwRENDERSTATESRCBLEND,&src);RwRenderStateGet(rwRENDERSTATEDESTBLEND,&dst);RwRenderStateGet(rwRENDERSTATETEXTUREFILTER,&filter);RwRenderStateGet(rwRENDERSTATETEXTUREADDRESS,&address);RwRenderStateGet(rwRENDERSTATETEXTURERASTER,&raster);
 RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)TRUE);RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)rwBLENDSRCALPHA);RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)rwBLENDINVSRCALPHA);
 int32_t hovered=-1;const bool drawn=s->draw_row(s->user,Re3MenuCanvas(),&row,&hovered)!=0;
 RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)uintptr_t(alpha));RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)uintptr_t(src));RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)uintptr_t(dst));RwRenderStateSet(rwRENDERSTATETEXTUREFILTER,(void*)uintptr_t(filter));RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS,(void*)uintptr_t(address));RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);
 if(drawn && hovered>=0){if(hovered<=9)menu.m_nHoverOption=HOVEROPTION_RADIO_0+hovered;else if(hovered==MOD_RADIO0)menu.m_nHoverOption=HOVEROPTION_MOD_RADIO0;}return drawn;
}
void Re3CampaignRadioRelease(){const auto* s=Service();if(s && s->renderer_release)s->renderer_release(s->user);}
