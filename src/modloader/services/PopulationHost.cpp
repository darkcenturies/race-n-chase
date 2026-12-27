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
#include <cmath>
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

// Distant ambient spawns must not spend the local quota. In particular a
// driver occupies a pedestrian slot even when the vehicle pool is empty.
struct LocalCount {
    const Re3PopulationWorld& world;
    float radiusSquared;
    bool cars;
    int nearby=0, distant=0, dispatch=0;
};
void CountEntity(void* data,const Re3PopulationEntity* e){
    auto& count=*static_cast<LocalCount*>(data);
    const float x=e->x-count.world.center_x,y=e->y-count.world.center_y;
    const bool nearby=x*x+y*y<=count.radiusSquared;
    if(count.cars){
        if(nearby && (e->flags&RE3_POP_RANDOM))++count.dispatch;
        if(!(e->flags&RE3_POP_RANDOM))return;
    }else if(e->flags&(RE3_POP_PLAYER|RE3_POP_IN_VEHICLE|RE3_POP_UNUSED|RE3_POP_SPECIAL))return;
    if(nearby)++count.nearby;
    else ++count.distant;
}
LocalCount Count(const Re3PopulationWorld& world,bool cars){
    float radius=(cars?130.f:51.f*world.ped_creation_multiplier/Gta2kPedSpawnScale)*world.generation_multiplier;
    LocalCount count{world,radius*radius,cars};
    world.enumerate(world.native_user,cars,CountEntity,&count);
    // Keep the native mission, parked, emergency and police accounting intact.
    if(cars)count.dispatch+=world.native_dispatch-world.random_cars;
    return count;
}
int Target(float value,int cap){
    if(!(value>0) || !std::isfinite(value))return 0;
    return int(std::ceil(Min(value,float(cap))));
}
bool AllowAmbient(const Re3PopulationWorld& world,float requested,bool far,bool cars){
    const int target=Target(requested,cars?world.max_cars:world.max_peds);
    if(!target)return false;
    const auto count=Count(world,cars);
    if(!far){
        if(cars)return count.nearby<target && count.dispatch<world.max_cars && world.vehicle_free>0 && world.ped_free>=8;
        return count.nearby<target && world.ped_free>=4;
    }
    const float scale=cars?Gta2kVehicleSpawnScale:Gta2kPedSpawnScale;
    if(count.distant>=int(target*(scale-1)) || count.nearby+count.distant>=int(target*scale))return false;
    const int localCars=Max(0,world.max_cars-(cars?count.dispatch:Count(world,true).dispatch));
    const float walkers=(world.zone_ped_density+world.zone_car_density)*world.road_density*world.ped_density*world.ped_number_multiplier;
    const int localPeds=cars?Max(0,Target(walkers,world.max_peds)-Count(world,false).nearby):Max(0,target-count.nearby);
    // Reserve room for local shortfalls, passengers, scripted groups and dispatch.
    if(world.ped_free<=24+localCars+localPeds)return false;
    return !cars || world.vehicle_free>15+localCars;
}
}
float Gta2kPedNativeMultiplier(){return CPopulation::PedCreationDistMultiplier()/Gta2kPedDistance(1);}
int Gta2kVehicleAmbientCount(){
    Re3PopulationWorld world{};
    if(!Context(world))return CCarCtrl::NumRandomCars;
    if(const auto* api=Re3CampaignSpatial())return api->vehicle_count(api->user,&world,0);
    return Count(world,true).nearby;
}
int Gta2kVehicleDispatchCount(){
    Re3PopulationWorld world{};
    if(!Context(world))return 0;
    if(const auto* api=Re3CampaignSpatial())return api->vehicle_count(api->user,&world,1);
    return Count(world,true).dispatch;
}
bool Gta2kVehiclePopulationAllowed(float target,bool extended){
    Re3PopulationWorld world{};
    if(!Context(world))return false;
    if(const auto* api=Re3CampaignSpatial())return api->population_allowed(api->user,&world,target,extended,1)!=0;
    return AllowAmbient(world,target,extended,true);
}
bool Gta2kPedPopulationAllowed(float target,bool extended){
    Re3PopulationWorld world{};
    if(!Context(world))return false;
    if(const auto* api=Re3CampaignSpatial())return api->population_allowed(api->user,&world,target,extended,0)!=0;
    return AllowAmbient(world,target,extended,false);
}
void Gta2kGenerateDistantPeds(float native){
    const float radius=native*TheCamera.GenerationDistMultiplier;
    float low=51.f*radius,high=Gta2kPedDistance(50.f*radius);
    if(const auto* api=Re3CampaignSpatial()){
        if(!api->distant_ped_band(api->user,native,TheCamera.GenerationDistMultiplier,&low,&high))return;
    }
    if(low>0 && high>low)CPopulation::AddToPopulation(low,high,low,high,true);
}
