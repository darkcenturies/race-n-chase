#include "common.h"
#include "CampaignGameplayHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Script.h"
#include "World.h"
#include "PlayerPed.h"
#include "Hud.h"
#include "Font.h"
#include "CampaignSeats.h"
#include "Vehicle.h"
#include "Pools.h"
#include <cstring>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
#if defined(RW_D3D11) || defined(INTEGRATED_BETA)
thread_local const Re3CampaignService* worldVisibilityApi = nullptr;
thread_local bool worldVisibilityBound = false;
#endif

const Re3CampaignService* Service(size_t required){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* api=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    return api && api->size>=required && api->version==1?api:nullptr;
}
}
#if defined(RW_D3D11) || defined(INTEGRATED_BETA)
Re3WorldVisibilityScope::Re3WorldVisibilityScope()
    : previous(worldVisibilityApi), wasBound(worldVisibilityBound)
{
    if (!worldVisibilityBound) {
        worldVisibilityApi = Service(RE3_CAMPAIGN_BYTES_THROUGH(world_entity_visible));
        worldVisibilityBound = true;
    }
}

Re3WorldVisibilityScope::~Re3WorldVisibilityScope()
{
    worldVisibilityApi = previous;
    worldVisibilityBound = wasBound;
}

#endif

#ifdef RW_D3D11
bool Re3CampaignOpeningBankActive()
{
    const auto* api = worldVisibilityBound ? worldVisibilityApi : Service(RE3_CAMPAIGN_BYTES_THROUGH(opening_bank_scene));
    return api && api->opening_bank_scene && api->opening_bank_scene(api->user);
}
#endif

bool Re3CampaignOpening(CRunningScript* script,int& hour,int& minute){
    const auto* api=Service(RE3_CAMPAIGN_BYTES_THROUGH(opening));auto& player=CWorld::Players[CWorld::PlayerInFocus];
    if(!api || !script || !player.m_pPed)return false;
    Re3CampaignOpeningInput input{sizeof(input),script->m_bIsMissionScript?1u:0u,int32_t(script->m_nIp)-SIZE_MAIN_SCRIPT,hour,minute,{}};
    std::memcpy(input.name,script->m_abScriptName,sizeof(input.name));
    Re3CampaignOpeningOutput output{};output.size=sizeof(output);
    if(!api->opening(api->user,&input,&output))return false;
    player.m_pPed->m_fHealth=output.health;player.m_pPed->m_fArmour=output.armour;
    player.m_bGetOutOfHospitalFree=output.hospital_free!=0;player.m_bGetOutOfJailFree=output.jail_free!=0;
    hour=output.hour;minute=output.minute;return true;
}
void Re3CampaignNewPlayer(CPlayerPed* player){if(const auto* api=Service(RE3_CAMPAIGN_BYTES_THROUGH(new_player_armour)))if(player)player->m_fArmour=api->new_player_armour;}
void Re3CampaignParamedic(int level){
    const auto* api=Service(RE3_CAMPAIGN_BYTES_THROUGH(hospital_reward));if(!api)return;auto& player=CWorld::Players[CWorld::PlayerInFocus];
    if(!api->hospital_reward(api->user,level,player.m_bGetOutOfHospitalFree?1u:0u))return;
    player.m_bGetOutOfHospitalFree=true;
    if(const auto* message=api->text(api->user,"PARAREW"))CHud::SetHelpMessage(const_cast<wchar*>(message),true);
}
const char* Re3CampaignApplicationName(){const auto* api=Service(RE3_CAMPAIGN_BYTES_THROUGH(application_name));return api && api->application_name?api->application_name:"Race'n'Chase";}
bool Re3CampaignWorldEntityVisible(CEntity* entity){
    if(!entity || !(entity->IsBuilding() || entity->IsObject() || entity->IsDummy()))return true;
    const auto* api =
#if defined(RW_D3D11) || defined(INTEGRATED_BETA)
        worldVisibilityBound ? worldVisibilityApi :
#endif
        Service(RE3_CAMPAIGN_BYTES_THROUGH(world_entity_visible));
    if(!api || !api->world_entity_visible)return true;
    const auto& p=entity->GetPosition();
    return api->world_entity_visible(api->user,entity->GetModelIndex(),p.x,p.y,p.z)!=0;
}
bool Gta2kCampaignShotgun(const CPed* ped,const CVehicle* vehicle){
    const auto* api=Service(RE3_CAMPAIGN_BYTES_THROUGH(opening_passenger));if(!api || !ped || !vehicle || ped->CharCreatedBy!=MISSION_CHAR)return false;
    for(auto* script=CTheScripts::pActiveScripts;script;script=script->next){
        Re3CampaignOpeningInput input{sizeof(input),script->m_bIsMissionScript?1u:0u,int32_t(script->m_nIp)-SIZE_MAIN_SCRIPT,0,0,{}};
        std::memcpy(input.name,script->m_abScriptName,sizeof(input.name));
        Re3CampaignPassengerBinding binding{sizeof(binding),0,0};
        if(!api->opening_passenger(api->user,&input,&binding))continue;
        // Script offsets are validated before asking the native interpreter;
        // only values cross the DLL boundary, never borrowed engine objects.
        const auto variables=CTheScripts::GetSizeOfVariableSpace();
        if(binding.ped_variable<8 || binding.vehicle_variable<8 ||
           binding.ped_variable%4 || binding.vehicle_variable%4 ||
           variables<4 || binding.ped_variable>variables-4 || binding.vehicle_variable>variables-4)return false;
        return ped==CPools::GetPedPool()->GetAt(*CTheScripts::GetPointerToScriptVariable(binding.ped_variable)) &&
            vehicle==CPools::GetVehiclePool()->GetAt(*CTheScripts::GetPointerToScriptVariable(binding.vehicle_variable));
    }
    return false;
}
