#include "common.h"
#include "MenuAudioService.h"
#include "MenuMusic.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "sampman.h"
#include "MusicManager.h"
#include <queue>
#include <mutex>
#include "oal/stream.h"
#include <cstring>
extern CStream* aStream[MAX_STREAMS];
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3MenuAudioService* Service(){
    const auto* host=Re3GetModApi(1);if(!host)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(menu_audio) || !campaign->menu_audio)return nullptr;
    const auto* api=campaign->menu_audio;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
uint32_t Available(void*){return aStream[0]?1u:0u;}
uint32_t Opened(void*){return aStream[0] && aStream[0]->IsOpened()?1u:0u;}
uint32_t Position(void*){return aStream[0]?aStream[0]->GetPosMS():0;}
uint32_t Length(void*){return aStream[0]?aStream[0]->GetLengthMS():0;}
uint32_t Open(void*,const char* file){
    if(!aStream[0] || !file || std::strlen(file)>=128)return 0;
    if(!aStream[0]->Open(file) || !aStream[0]->Setup()){aStream[0]->Close();return 0;}return 1;
}
void Stop(void*){SampleManager.StopStreamedFile();}
void Loop(void*){if(aStream[0]){aStream[0]->SetLoopCount(0);aStream[0]->SetVolume(0);}}
void Seek(void*,uint32_t position){if(aStream[0])aStream[0]->SetPosMS(position);}
void Start(void*){if(aStream[0])aStream[0]->Start();}
void Volume(void*,uint32_t loading){if(loading)SampleManager.SetMusicFadeVolume(127);SampleManager.SetStreamedVolumeAndPan(100,63,FALSE);}
void Unpause(void*){if(aStream[0])aStream[0]->SetPause(false);}
const Re3MenuAudioHost host{sizeof(host),1,nullptr,Available,Opened,Position,Length,Open,Stop,Loop,Seek,Start,Volume,Unpause};
}
bool Gta2kMenuMusicOwnsStream(){const auto* api=Service();return api && api->owns_stream(api->user)!=0;}
bool Gta2kServiceMenuMusic(bool eligible,bool preview){const auto* api=Service();return api && api->service(api->user,&host,eligible?1u:0u,preview?1u:0u,0)!=0;}
void Gta2kMenuMusicStreamClosed(){if(const auto* api=Service())api->stream_closed(api->user,Opened(nullptr),Position(nullptr));}
void Gta2kMenuMusicChanged(int8,int8 selected){if(const auto* api=Service())api->select_track(api->user,selected);}
void Gta2kServiceLoadingMusic(){
    if(MusicManager.m_nMusicMode==MUSICMODE_CUTSCENE)return;
    if(const auto* api=Service())api->service(api->user,&host,1,0,1);
}
