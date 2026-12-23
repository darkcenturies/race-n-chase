#include "common.h"
#include "SpatialService.h"
#include "PopulationRange.h"
#include "DistanceControls.h"
#include "Pools.h"
#include "Population.h"
#include "CarCtrl.h"
#include "Camera.h"
#include "World.h"
#include "IniFile.h"
#include "Zones.h"
const Re3SpatialService* Re3CampaignSpatial();
namespace {
void Enumerate(void*,uint32_t vehicles,Re3PopulationConsumer consumer,void* user){
    if(!consumer)return;
    if(vehicles){
        auto* pool=CPools::GetVehiclePool();if(!pool)return;
        for(int i=0;i<pool->GetSize();++i)if(auto* vehicle=pool->GetSlot(i)){
            const auto& point=vehicle->GetPosition();uint32_t flags=0;
            if(vehicle->VehicleCreatedBy==RANDOM_VEHICLE)flags|=RE3_POP_RANDOM;
            if(vehicle->VehicleCreatedBy==MISSION_VEHICLE)flags|=RE3_POP_MISSION;
            if(vehicle->VehicleCreatedBy==PARKED_VEHICLE)flags|=RE3_POP_PARKED;
            if(vehicle->bIsLawEnforcer)flags|=RE3_POP_LAW;
            if(vehicle->bIsAmbulanceOnDuty)flags|=RE3_POP_AMBULANCE;
            if(vehicle->bIsFireTruckOnDuty)flags|=RE3_POP_FIRE;
            const Re3PopulationEntity entity{point.x,point.y,point.z,flags};consumer(user,&entity);
        }
    }else{
        auto* pool=CPools::GetPedPool();if(!pool)return;
        for(int i=0;i<pool->GetSize();++i)if(auto* ped=pool->GetSlot(i)){
            const auto& point=ped->GetPosition();uint32_t flags=0;
            if(ped->IsPlayer())flags|=RE3_POP_PLAYER;
            if(ped->bInVehicle)flags|=RE3_POP_IN_VEHICLE;
            if(ped->m_nPedType==PEDTYPE_SPECIAL)flags|=RE3_POP_SPECIAL;
            if(ped->m_nPedType==PEDTYPE_UNUSED1)flags|=RE3_POP_UNUSED;
            const Re3PopulationEntity entity{point.x,point.y,point.z,flags};consumer(user,&entity);
        }
    }
}
bool Context(Re3PopulationWorld& out){
    auto* vehicles=CPools::GetVehiclePool();auto* peds=CPools::GetPedPool();if(!vehicles || !peds)return false;
    const auto center=FindPlayerCentreOfWorld(CWorld::PlayerInFocus);CZoneInfo zone{};
    CTheZones::GetZoneInfoForTimeOfDay(&center,&zone);
    const auto& player=CWorld::Players[CWorld::PlayerInFocus];out={};out.size=sizeof(out);out.enumerate=Enumerate;
    out.center_x=center.x;out.center_y=center.y;out.generation_multiplier=TheCamera.GenerationDistMultiplier;
    out.ped_creation_multiplier=CPopulation::PedCreationDistMultiplier();
    out.random_cars=CCarCtrl::NumRandomCars;
    out.native_dispatch=CCarCtrl::NumFiretrucksOnDuty+CCarCtrl::NumAmbulancesOnDuty+CCarCtrl::NumParkedCars+CCarCtrl::NumMissionCars+CCarCtrl::NumLawEnforcerCars+CCarCtrl::NumRandomCars;
    out.native_parked=CCarCtrl::NumParkedCars;
    out.max_cars=CCarCtrl::MaxNumberOfCarsInUse;out.max_peds=CPopulation::MaxNumberOfPedsInUse;
    out.vehicle_free=vehicles->GetSize()-vehicles->GetNoOfUsedSpaces();out.ped_free=peds->GetSize()-peds->GetNoOfUsedSpaces();
    out.zone_ped_density=float(zone.pedDensity);out.zone_car_density=float(zone.carDensity);out.road_density=player.m_fRoadDensity;
    out.ped_density=CPopulation::PedDensityMultiplier;out.ped_number_multiplier=CIniFile::PedNumberMultiplier;out.car_number_multiplier=CIniFile::CarNumberMultiplier;return true;
}
}
float Gta2kPedNativeMultiplier(){return CPopulation::PedCreationDistMultiplier()/Gta2kPedDistance(1);}
int Gta2kVehicleAmbientCount(){
    const auto* api=Re3CampaignSpatial();if(!api)return CCarCtrl::NumRandomCars;
    Re3PopulationWorld world{};return Context(world)?api->vehicle_count(api->user,&world,0):CCarCtrl::NumRandomCars;
}
int Gta2kVehicleDispatchCount(){
    const auto* api=Re3CampaignSpatial();
    Re3PopulationWorld world{};if(!Context(world))return 0;
    return api?api->vehicle_count(api->user,&world,1):world.native_dispatch;
}
bool Gta2kVehiclePopulationAllowed(float target,bool extended){
    const auto* api=Re3CampaignSpatial();Re3PopulationWorld world{};
    return api && Context(world) && api->population_allowed(api->user,&world,target,extended?1u:0u,1)!=0;
}
bool Gta2kPedPopulationAllowed(float target,bool extended){
    const auto* api=Re3CampaignSpatial();Re3PopulationWorld world{};
    return api && Context(world) && api->population_allowed(api->user,&world,target,extended?1u:0u,0)!=0;
}
void Gta2kGenerateDistantPeds(float native){
    const auto* api=Re3CampaignSpatial();if(!api)return;float low=0,high=0;
    if(api->distant_ped_band(api->user,native,TheCamera.GenerationDistMultiplier,&low,&high))CPopulation::AddToPopulation(low,high,low,high,true);
}
