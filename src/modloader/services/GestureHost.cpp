#include "common.h"
#include "GestureService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "PlayerInsult.h"
#include "PlayerPed.h"
#include "Vehicle.h"
#include "Pools.h"
#include "World.h"
#include "Pad.h"
#include "Timer.h"
#include "Frontend.h"
#include "Camera.h"
#include "CutsceneMgr.h"
#include "Replay.h"
#include "PhotoMode.h"
#include "AnimManager.h"
#include "AnimBlendAssociation.h"
#include "RpAnimBlend.h"
#include "Streaming.h"
#include "ModelIndices.h"
#include "ModelInfo.h"
#include "Hud.h"
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3GestureService* Service(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(gesture) || !campaign->gesture)return nullptr;
    const auto* api=campaign->gesture;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
Re3GestureToken Token(CPed* ped){return {CPools::GetPedRef(ped),RE3_GESTURE_PED,uint64_t(reinterpret_cast<uintptr_t>(ped))};}
Re3GestureToken Token(CVehicle* vehicle){return {CPools::GetVehicleRef(vehicle),RE3_GESTURE_VEHICLE,uint64_t(reinterpret_cast<uintptr_t>(vehicle))};}
CEntity* Entity(const Re3GestureToken* token){
    if(!token || !token->identity || token->reference<0)return nullptr;
    CEntity* entity=nullptr;
    const int index=token->reference>>8;
    if(token->kind==RE3_GESTURE_PED && CPools::GetPedPool() && index<CPools::GetPedPool()->GetSize())entity=CPools::GetPed(token->reference);
    if(token->kind==RE3_GESTURE_VEHICLE && CPools::GetVehiclePool() && index<CPools::GetVehiclePool()->GetSize())entity=CPools::GetVehicle(token->reference);
    return uint64_t(reinterpret_cast<uintptr_t>(entity))==token->identity?entity:nullptr;
}
CAnimBlendAssociation* Animation(CPed* ped){return ped->GetClump()?RpAnimBlendClumpGetAssociation(ped->GetClump(),ANIM_STD_PARTIAL_FUCKU):nullptr;}
Re3GestureActor Facts(CPed* ped){
    uint32_t flags=0;
    if(ped->IsPlayer())flags|=RE3_GESTURE_PLAYER;
    if(ped->GetClump())flags|=RE3_GESTURE_CLUMP;
    if(!ped->DyingOrDead())flags|=RE3_GESTURE_ALIVE;
    if(ped->IsPedInControl())flags|=RE3_GESTURE_IN_CONTROL;
    if(ped->bInVehicle)flags|=RE3_GESTURE_IN_VEHICLE;
    if(ped->bIsInTheAir)flags|=RE3_GESTURE_AIRBORNE;
    if(ped->bIsLanding)flags|=RE3_GESTURE_LANDING;
    if(ped->bIsAttacking)flags|=RE3_GESTURE_ATTACKING;
    if(ped->bIsAimingGun)flags|=RE3_GESTURE_AIMING;
    if(ped->bIsRestoringGun)flags|=RE3_GESTURE_RESTORING_GUN;
    auto* animation=Animation(ped);if(animation)flags|=RE3_GESTURE_ANIMATION;
    const auto& p=ped->GetPosition();return {Token(ped),p.x,p.y,p.z,flags,uint64_t(reinterpret_cast<uintptr_t>(animation))};
}
Re3GestureActor Facts(CVehicle* vehicle){
    const auto& p=vehicle->GetPosition();return {Token(vehicle),p.x,p.y,p.z,vehicle->GetStatus()==STATUS_WRECKED?0u:uint32_t(RE3_GESTURE_ALIVE),0};
}
uint32_t Actor(void*,const Re3GestureToken* token,Re3GestureActor* out){
    if(!out)return 0;auto* entity=Entity(token);if(!entity)return 0;
    *out=token->kind==RE3_GESTURE_PED?Facts(static_cast<CPed*>(entity)):Facts(static_cast<CVehicle*>(entity));return 1;
}
uint32_t Frame(void*,Re3GestureFrame* out){
    if(!out || out->size<sizeof(*out) || !CPools::GetPedPool())return 0;
    auto* player=FindPlayerPed();if(!player)return 0;
    uint32_t blocked=0;
    if(FrontEndMenuManager.m_bMenuActive)blocked|=RE3_GESTURE_MENU;
    if(CTimer::GetIsPaused())blocked|=RE3_GESTURE_PAUSED;
    if(CCutsceneMgr::IsCutsceneProcessing())blocked|=RE3_GESTURE_CUTSCENE;
    if(TheCamera.m_WideScreenOn)blocked|=RE3_GESTURE_WIDESCREEN;
    if(CReplay::IsPlayingBack())blocked|=RE3_GESTURE_REPLAY;
    if(CPhotoMode::IsPhotoModeEnabled())blocked|=RE3_GESTURE_PHOTO;
    if(CPad::GetPad(0)->DisablePlayerControls)blocked|=RE3_GESTURE_CONTROLS_DISABLED;
    auto* model=CModelInfo::GetModelInfo(MI_FINGERS);
    *out={sizeof(*out),CTimer::GetTimeInMilliseconds(),blocked,model && model->GetRwObject()?1u:0u,Facts(player)};return 1;
}
void Enumerate(void*,Re3GestureConsumer consumer,void* user){
    if(!consumer)return;
    if(auto* pool=CPools::GetPedPool())for(int i=0;i<pool->GetSize();++i)if(auto* ped=pool->GetSlot(i)){const auto actor=Facts(ped);consumer(user,&actor);}
    if(auto* pool=CPools::GetVehiclePool())for(int i=0;i<pool->GetSize();++i)if(auto* vehicle=pool->GetSlot(i)){const auto actor=Facts(vehicle);consumer(user,&actor);}
}
uint32_t KeyDown(void*,uint32_t key){return key<128 && CPad::GetPad(0)->GetCharJustDown(int(key))?1u:0u;}
uint32_t LineOfSight(void*,const Re3GestureActor* from,const Re3GestureActor* to){
    if(!from || !to || !Entity(&from->token) || !Entity(&to->token))return 0;
    return CWorld::GetIsLineOfSightClear(CVector(from->x,from->y,from->z+.5f),CVector(to->x,to->y,to->z+.5f),true,false,false,true,true,true)?1u:0u;
}
void RequestAsset(void*){CStreaming::RequestModel(MI_FINGERS,0);}
uint32_t Begin(void*,const Re3GestureToken* actor,const Re3GestureToken* target,const Re3GestureAction* action,int32_t* oldWeapon,uint64_t* animation){
    if(!actor || actor->kind!=RE3_GESTURE_PED || !action || action->size<sizeof(*action) || !oldWeapon || !animation)return 0;
    auto* entity=Entity(actor);auto* look=Entity(target);
    if(!entity || entity!=FindPlayerPed() || !look)return 0;
    auto* player=static_cast<CPlayerPed*>(entity);
    auto* model=CModelInfo::GetModelInfo(MI_FINGERS);
    if(!player->GetClump() || player->DyingOrDead() || Animation(player) || !model || !model->GetRwObject())return 0;
    const auto old=player->m_currentWeapon;
    if(!player->HasWeapon(WEAPONTYPE_UNARMED))player->GiveWeapon(WEAPONTYPE_UNARMED,0);
    player->SetCurrentWeapon(WEAPONTYPE_UNARMED);player->m_nSelectedWepSlot=WEAPONTYPE_UNARMED;
    auto* anim=CAnimManager::BlendAnimation(player->GetClump(),ASSOCGRP_STD,ANIM_STD_PARTIAL_FUCKU,action->blend_speed);
    if(!anim){player->m_nSelectedWepSlot=old;player->SetCurrentWeapon(old);return 0;}
    auto* oldTarget=player->m_pLookTarget;player->m_pLookTarget=nil;
    if(oldTarget)oldTarget->PruneReferences();
    player->m_lookTimer=0;player->SetLookFlag(look,true);player->m_lookTimer=CTimer::GetTimeInMilliseconds()+action->look_ms;
    player->bShakeFist=false;player->m_fRotationCur=player->m_fRotationDest=action->heading;player->SetHeading(action->heading);
    player->AddWeaponModel(MI_FINGERS);
    anim->flags|=ASSOC_DELETEFADEDOUT|ASSOC_FADEOUTWHENDONE;anim->SetDeleteCallback(FinishFuckUCB,player);
    *oldWeapon=old;*animation=uint64_t(reinterpret_cast<uintptr_t>(anim));return 1;
}
void Restore(void*,const Re3GestureToken* actor,int32_t previous,uint64_t animation,uint32_t cancel,float fadeSpeed){
    if(!actor || actor->kind!=RE3_GESTURE_PED)return;
    auto* entity=Entity(actor);if(!entity || !entity->IsPed())return;
    auto* player=static_cast<CPed*>(entity);if(!player->IsPlayer() || !player->GetClump())return;
    auto* anim=Animation(player);
    if(anim && uint64_t(reinterpret_cast<uintptr_t>(anim))!=animation)return;
    if(cancel && anim){anim->SetDeleteCallback(nil,nil);anim->blendDelta=fadeSpeed;anim->flags|=ASSOC_DELETEFADEDOUT;}
    if(player->m_wepModelID==MI_FINGERS)player->RemoveWeaponModel(0);
    if(previous>=0 && previous<WEAPONTYPE_TOTALWEAPONS && player->m_currentWeapon==WEAPONTYPE_UNARMED && !player->DyingOrDead()){
        static_cast<CPlayerPed*>(player)->m_nSelectedWepSlot=previous;player->SetCurrentWeapon(previous);
    }
}
void Help(void*,const uint16_t* text){if(text)CHud::SetHelpMessage(const_cast<wchar*>(reinterpret_cast<const wchar*>(text)),false);}
const Re3GestureHost callbacks{sizeof(Re3GestureHost),nullptr,Frame,Actor,Enumerate,KeyDown,LineOfSight,RequestAsset,Begin,Restore,Help};
}
void Gta2kPlayerInsultUpdate(){if(const auto* api=Service())api->update(api->user,&callbacks);}
bool Gta2kPlayerInsultRequest(){const auto* api=Service();return api && api->request(api->user,&callbacks)!=0;}
void Gta2kPlayerInsultReset(){if(const auto* api=Service())api->reset(api->user);}
