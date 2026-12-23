#include "common.h"
#include "sampman.h"
#include "ParticleObject.h"
#include "Gta3dBehavior.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include <algorithm>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3BehaviorService* Service(size_t required){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(behavior) || !campaign->behavior)return nullptr;
    const auto* api=campaign->behavior;return api->size>=required && api->version==1?api:nullptr;
}
const Re3BehaviorAudioIds ids{sizeof(Re3BehaviorAudioIds),{
    SFX_CAR_REV_1,SFX_CAR_REV_2,SFX_CAR_REV_3,SFX_CAR_REV_4,SFX_CAR_REV_5,SFX_CAR_REV_6,SFX_CAR_REV_7,SFX_CAR_REV_8,SFX_CESNA_IDLE,
    SFX_CAR_HORN_56CHEV,SFX_CAR_HORN_BMW328,SFX_CAR_HORN_BUS,SFX_CAR_HORN_BUS2,SFX_CAR_HORN_JEEP,SFX_CAR_HORN_PICKUP,SFX_CAR_HORN_PORSCHE,SFX_CAR_HORN_TRUCK,
    SFX_AMBULANCE_SIREN_SLOW,SFX_CAR_ALARM_1,SFX_ICE_CREAM_TUNE,SFX_POLICE_SIREN_SLOW},
    {SFX_BANK_0,SFX_BANK_PACARD,SFX_BANK_PATHFINDER,SFX_BANK_SPIDER,SFX_BANK_MERC,SFX_BANK_TRUCK,SFX_BANK_HOTROD}};
}
bool Gta2kGta3dParticles(){const auto* api=Service(RE3_BEHAVIOR_BYTES_THROUGH(custom_particles));return api && api->custom_particles(api->user)!=0;}
bool Gta2kGta3dVehicleSound(int model,std::array<int,7>& values){
    const auto* api=Service(RE3_BEHAVIOR_BYTES_THROUGH(vehicle_sound));if(!api)return false;int32_t copied[7]{};
    if(!api->vehicle_sound(api->user,model,&ids,copied,7))return false;
    std::copy(copied,copied+7,values.begin());return true;
}
unsigned Gta2kGta3dVehicleSoundCount(){const auto* api=Service(RE3_BEHAVIOR_BYTES_THROUGH(sound_count));return api?api->sound_count(api->user):0;}
namespace {
unsigned ParticleKind(unsigned native){
    switch(native){
    case POBJECT_PAVEMENT_STEAM:case POBJECT_WALL_STEAM:case POBJECT_DARK_SMOKE:
    case POBJECT_SMALL_FIRE:case POBJECT_BIG_FIRE:case POBJECT_FIRE_TRAIL:return RE3_PARTICLE_OBJECT_FULL_RATE;
    case POBJECT_CAR_WATER_SPLASH:case POBJECT_PED_WATER_SPLASH:return RE3_PARTICLE_OBJECT_WATER_SPLASH;
    case POBJECT_SPLASHES_AROUND:return RE3_PARTICLE_OBJECT_AROUND;
    default:return RE3_PARTICLE_OBJECT_OTHER;
    }
}
}
unsigned Gta2kGta3dParticleSkip(unsigned kind,unsigned original){const auto* api=Service(RE3_BEHAVIOR_BYTES_THROUGH(particle_skip));return api?api->particle_skip(api->user,ParticleKind(kind),original):original;}
unsigned Gta2kGta3dParticleCycles(unsigned kind,unsigned original){const auto* api=Service(RE3_BEHAVIOR_BYTES_THROUGH(particle_cycles));return api?api->particle_cycles(api->user,ParticleKind(kind),original):original;}
bool Gta2kGta3dBoatPropellerSplash(){const auto* api=Service(RE3_BEHAVIOR_BYTES_THROUGH(boat_propeller_splash));return !api || api->boat_propeller_splash(api->user)!=0;}
