#include "common.h"
#include "WorldRestorations.h"
#include "WorldService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Pickups.h"
#include "Object.h"
#include "PlayerPed.h"
#include "Vehicle.h"
#include "Camera.h"
#include "CutsceneMgr.h"
#include "Replay.h"
#include "Pad.h"
#include "Timer.h"
#include "World.h"
#include "WaterLevel.h"
#include "Streaming.h"
#include "ModelIndices.h"
#include "ColPoint.h"
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3WorldService* Service(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(world) || !campaign->world)return nullptr;
    const auto* world=campaign->world;
    return world->size>=sizeof(*world) && world->version==1?world:nullptr;
}
CPickup* Owned(int32_t handle,uint64_t object){
    if(handle==-1)return nullptr;
    const int slot=CPickups::GetActualPickupIndex(handle);
    if(slot<0 || slot>=NUMPICKUPS)return nullptr;
    auto& pickup=CPickups::aPickUps[slot];
    return pickup.m_eType!=PICKUP_NONE &&
        (uint64_t(reinterpret_cast<uintptr_t>(pickup.m_pObject))==object || (pickup.m_bRemoved && !pickup.m_pObject))?&pickup:nullptr;
}
uint32_t Query(void*,int32_t handle,uint64_t object){const auto* pickup=Owned(handle,object);return pickup?(pickup->m_bRemoved?2u:1u):0u;}
void Remove(void*,int32_t handle,uint64_t object){if(Owned(handle,object))CPickups::RemovePickUp(handle);}
uint32_t Water(void*,const Re3WorldPoint* point,uint32_t touching,float* level){
    return CWaterLevel::GetWaterLevel(point->x,point->y,point->z,level,touching!=0)?1u:0u;
}
uint32_t Ground(void*,const Re3WorldPoint* point,float* level){
    bool found=false;*level=CWorld::FindGroundZFor3DCoord(point->x,point->y,point->z,&found);return found?1u:0u;
}
uint32_t Vertical(void*,const Re3WorldPoint* top,float bottom,float* ground,float* normal){
    CColPoint hit{};CEntity* entity=nullptr;
    if(!CWorld::ProcessVerticalLine(CVector(top->x,top->y,top->z),bottom,hit,entity,true,false,false,true,false,false,nullptr))return 0;
    *ground=hit.point.z;*normal=hit.normal.z;return 1;
}
uint32_t Spawn(void*,uint32_t kind,const Re3WorldPoint* point,int32_t* handle,uint64_t* object){
    if(kind>RE3_WORLD_SEA_MINE)return 0;
    const int limit=kind==RE3_WORLD_SEA_MINE?NUMPICKUPS:NUMGENERALPICKUPS;
    bool free=false;for(int i=0;i<limit;++i)free|=CPickups::aPickUps[i].m_eType==PICKUP_NONE;
    if(!free)return 0; // Never evict ordinary money/timeout pickups.
    const int model=kind==RE3_WORLD_CAMERA?MI_PICKUP_CAMERA:kind==RE3_WORLD_LAND_MINE?MI_CARMINE:MI_NAUTICALMINE;
    const uint8 type=kind==RE3_WORLD_CAMERA?PICKUP_ON_STREET:kind==RE3_WORLD_LAND_MINE?PICKUP_MINE_INACTIVE:PICKUP_NAUTICAL_MINE_INACTIVE;
    CStreaming::RequestModel(model,0);CStreaming::LoadAllRequestedModels(false);
    const int32 generated=CPickups::GenerateNewOne(CVector(point->x,point->y,point->z),model,type,0);
    const int slot=CPickups::GetActualPickupIndex(generated);
    auto* created=slot>=0 && slot<NUMPICKUPS?CPickups::aPickUps[slot].m_pObject:nullptr;
    CStreaming::SetModelIsDeletable(model);
    if(!created){if(slot>=0 && slot<NUMPICKUPS)CPickups::RemovePickUp(generated);return 0;}
    *handle=generated;*object=uint64_t(reinterpret_cast<uintptr_t>(created));return 1;
}
uint32_t CameraActive(void*){return CPickups::bPickUpcamActivated?1u:0u;}
void Restore(void*){TheCamera.RestoreWithJumpCut();}
void ClearCamera(void*){CPickups::bPickUpcamActivated=false;CPickups::pPlayerVehicle=nullptr;}
const Re3WorldHost callbacks{sizeof(Re3WorldHost),nullptr,Query,Spawn,Remove,Water,Ground,Vertical,CameraActive,Restore,ClearCamera};
}
void Gta2kWorldPickupsUpdate(){
    const auto* api=Service();if(!api)return;
    Re3WorldFrame frame{};frame.size=sizeof(frame);frame.now=CTimer::GetTimeInMilliseconds();
    auto* player=FindPlayerPed();auto* vehicle=FindPlayerVehicle();
    if(player && !player->DyingOrDead() && !CCutsceneMgr::IsCutsceneProcessing() && !CReplay::IsPlayingBack() && !CPad::GetPad(0)->DisablePlayerControls)frame.flags|=RE3_WORLD_AVAILABLE;
    if(vehicle){if(vehicle->IsCar())frame.flags|=RE3_WORLD_CAR;if(vehicle->IsBoat())frame.flags|=RE3_WORLD_BOAT;}
    if(CPickups::bPickUpcamActivated)frame.flags|=RE3_WORLD_CAMERA_ACTIVE;
    if(player){const auto& point=FindPlayerCoors();frame.player={point.x,point.y,point.z};}
    frame.vehicle=uint64_t(reinterpret_cast<uintptr_t>(vehicle));frame.camera_vehicle=uint64_t(reinterpret_cast<uintptr_t>(CPickups::pPlayerVehicle));
    api->update(api->user,&frame,&callbacks);
}
bool Gta2kWorldPickupLocation(int index,CVector& anchor){
    if(const auto* api=Service()){Re3WorldPoint point{};if(api->location(api->user,index,&point)){anchor=CVector(point.x,point.y,point.z);return true;}}return false;
}
void Gta2kWorldPickupsClear(){if(const auto* api=Service())api->clear(api->user);}
void Gta2kWorldPickupsReset(){if(const auto* api=Service())api->reset(api->user);}
void Gta2kWorldCameraOwnControl(bool value){if(const auto* api=Service())api->own_control(api->user,value?1u:0u);}
void Gta2kWorldCameraYield(){if(const auto* api=Service())api->yield_camera(api->user);}
void Gta2kWorldCameraCollected(CObject* object){if(const auto* api=Service())api->collected(api->user,uint64_t(reinterpret_cast<uintptr_t>(object)));}
