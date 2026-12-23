#include "common.h"
#include "FrameRate.h"
#include "Timer.h"
#include "Re3ModApi.h"
#include "CampaignService.h"
#include "TimingService.h"
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3TimingService* Timing(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(timing) || campaign->version!=1)return nullptr;
    const auto* api=campaign->timing;return api && api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
}
void ExtendedFrameRateUpdate(double real) noexcept {if(const auto* api=Timing())api->update(api->user,CTimer::GetTimeStep(),real,CTimer::GetIsPaused()?1u:0u);}
bool ExtendedFrameRate(int group) noexcept {const auto* api=Timing();return api && api->active(api->user,group)!=0;}
bool ExtendedTick(int group) noexcept {const auto* api=Timing();return !api || api->tick(api->user,group)!=0;}
uint32_t ExtendedTickCounter(int group) noexcept {const auto* api=Timing();return api?api->counter(api->user,group,CTimer::GetFrameCounter()):CTimer::GetFrameCounter();}
float ExtendedFrames(int group) noexcept {const auto* api=Timing();return api?api->frames(api->user,group,CTimer::GetTimeStep()):1.f;}
float ExtendedDecay(int group,float value) noexcept {const auto* api=Timing();return api?api->decay(api->user,group,value,CTimer::GetTimeStep()):value;}
float ExtendedBlend(int group,float value) noexcept {const auto* api=Timing();return api?api->blend(api->user,group,value,CTimer::GetTimeStep()):value;}
float ExtendedRealFrames(int group) noexcept {const auto* api=Timing();return api?api->real_frames(api->user,group):1.f;}
float ExtendedSupportTimeStep(int group) noexcept {const auto* api=Timing();return api?api->support_step(api->user,group,CTimer::GetTimeStep()):CTimer::GetTimeStep();}
int ExtendedVibrationDuration(int pad,int remaining) noexcept {const auto* api=Timing();return api?api->vibration(api->user,pad,remaining,CTimer::GetTimeStep()):remaining;}
