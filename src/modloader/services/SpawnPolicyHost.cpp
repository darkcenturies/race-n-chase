#include "SpawnPolicyHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
bool Re3SuppressPoliceSpawn(float x,float y,float z,bool roadblock){
 const auto* api=Re3GetModApi(RE3_MOD_API_VERSION);
 if(!api || !api->service)return false;
 const auto* mod=static_cast<const Re3CampaignService*>(api->service("gta2k-campaign",1));
 return mod && mod->version==1 && mod->size>=RE3_CAMPAIGN_BYTES_THROUGH(suppress_police_spawn) && mod->suppress_police_spawn && mod->suppress_police_spawn(mod->user,x,y,z,roadblock?1u:0u);
}
