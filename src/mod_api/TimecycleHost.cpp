#include "common.h"
#include "TimecycleService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "TimecycleChoice.h"
#include "Timecycle.h"
#include "Frontend.h"
#include "frontendoption.h"
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
std::int8_t Gta2kTimecycle=0;
namespace {
const Re3TimecycleService* Service(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(timecycle) || !campaign->timecycle)return nullptr;
    const auto* api=campaign->timecycle;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
void Reload(void*){CTimeCycle::Initialise();}
void Update(void*){CTimeCycle::Update();}
void Sync(const Re3TimecycleService* api){
    if(!api)return;Gta2kTimecycle=std::int8_t(api->choice(api->user));
    for(auto& entry:aScreens[MENUPAGE_GRAPHICS_SETTINGS].m_aEntries)
        if(entry.m_Action==MENUACTION_CFO_SELECT && entry.m_CFOSelect && entry.m_CFOSelect->value==&Gta2kTimecycle)
            entry.m_CFOSelect->displayedValue=entry.m_CFOSelect->lastSavedValue=Gta2kTimecycle;
}
}
bool Re3CampaignTimecycleAvailable(){return Service()!=nullptr;}
bool Gta2kTimecycleReady(){const auto* api=Service();return api && api->ready(api->user);}
bool Gta2kTimecycleReloading(){const auto* api=Service();return api && api->reloading(api->user);}
bool Gta2kLoadTimecycle(unsigned char* buffer,int capacity){const auto* api=Service();if(!api || capacity<=0)return false;const bool loaded=api->load(api->user,buffer,uint32_t(capacity))!=0;Sync(api);return loaded;}
void Gta2kTimecycleChanged(signed char,signed char after){
    const auto* api=Service();if(!api)return;
    const Re3TimecycleHost callbacks{sizeof(Re3TimecycleHost),FrontEndMenuManager.m_bGameNotLoaded?0u:1u,nullptr,Reload,Update};
    api->select(api->user,after,&callbacks);Sync(api);
}
