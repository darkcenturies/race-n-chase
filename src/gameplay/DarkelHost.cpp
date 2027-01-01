#include "common.h"
#include "DarkelHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Pools.h"
#include "Ped.h"
#include "Timer.h"
#include "World.h"
#include "General.h"
#include "FileMgr.h"
#include "AnimManager.h"
#include "AnimBlendAssociation.h"
#include "AnimBlendClumpData.h"
#include "RpAnimBlend.h"
#include "CutsceneMgr.h"
#include <cmath>
#include <filesystem>
#include <new>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
#include "CollectionFeatures.h"
#include "RncPlugin.h"
#include "MissionEvents.h"
extern bool BetaVanBegin();
extern int BetaVanTick(uint32_t);
extern void BetaVanEnd();
extern bool BetaDarkelStory();
extern void BetaEndShot();
extern bool BetaShotActive();
extern bool BetaHoldShot(uint32_t);
extern void BetaStartShot(int,Re3DarkelPoint,uint32_t);
bool BetaDarkelInstalled(){
    if (!CollectionFeatures::BetaStory() || !RncPlugin::available(CollectionFeatures::FeatureOwner("StoryDarkel"))) return false;
    static const bool installed = []{
        std::error_code ec;
        const auto* base = std::getenv("GTA_COLLECTION_MOD_MENU");
        if (!base) return false;
        const auto* table=WeaponBindings::Asset("rewardTable");
        if (!table || !std::filesystem::is_regular_file(std::filesystem::path(base)/table,ec)) return false;
        for (auto file : {"betadk.dat","betadk.ide","betadk.img","betadk.dir","betadk.col"})
            if (!std::filesystem::is_regular_file(std::filesystem::path(base)/"models"/file,ec)) return false;
        return true;
    }();
    return installed;
}
const Re3DarkelService* Re3CampaignDarkel(){
 const bool story = CollectionFeatures::DarkelActive() && BetaDarkelInstalled();
 if(story){
    static const auto* pack=[]{
        using Start=const Re3DarkelService*(*)(const wchar_t*,const MissionEvents&);
        const auto start=RncPlugin::resolve<Start>("DarkelMissions","Start");
        const MissionEvents events{BetaVanBegin,BetaVanTick,BetaVanEnd,BetaDarkelStory,
                                   BetaEndShot,BetaShotActive,BetaHoldShot,BetaStartShot};
        return start ? start(std::filesystem::current_path().c_str(),events) : nullptr;
    }();
    return pack;
 }
 const auto* api=Re3GetModApi(1);if(!api || !api->service)return nullptr;
 const auto* c=static_cast<const Re3CampaignService*>(api->service("gta2k-campaign",1));
 if(!c || c->size<RE3_CAMPAIGN_BYTES_THROUGH(darkel) || !c->darkel)return nullptr;
 const auto* d=c->darkel;return d->size>=sizeof(*d) && d->version==1 && d->enabled(d->user)?d:nullptr;
}
namespace {
Re3DarkelToken Token(CPed* p){return {CPools::GetPedRef(p),RE3_DARKEL_PED,uint64_t(reinterpret_cast<uintptr_t>(p))};}
CPed* Ped(const Re3DarkelToken* t){
 auto* pool=CPools::GetPedPool();if(!t || !t->identity || t->kind!=RE3_DARKEL_PED || t->reference<0 || !pool || (t->reference>>8)>=pool->GetSize())return nullptr;
 auto* p=CPools::GetPed(t->reference);return uint64_t(reinterpret_cast<uintptr_t>(p))==t->identity?p:nullptr;
}
Re3DarkelPed Facts(CPed* p){
 uint32_t flags=0;
 if(p->IsPlayer())flags|=RE3_DARKEL_PLAYER;if(p->DyingOrDead())flags|=RE3_DARKEL_DEAD;
 if(p->bInVehicle)flags|=RE3_DARKEL_IN_VEHICLE;if(p->bFireProof)flags|=RE3_DARKEL_FIREPROOF;
 if(p->m_pFire)flags|=RE3_DARKEL_FIRE;if(p->CharCreatedBy==MISSION_CHAR)flags|=RE3_DARKEL_MISSION_ACTOR;
 if(p->IsPedInControl())flags|=RE3_DARKEL_IN_CONTROL;if(p->bIsStanding)flags|=RE3_DARKEL_STANDING;
 if(p->m_nPedState==PED_PAUSE)flags|=RE3_DARKEL_PAUSE_STATE;if(p->m_nPedState==PED_ON_FIRE)flags|=RE3_DARKEL_PANIC_STATE;
 if(p->m_rwObject)flags|=RE3_DARKEL_CLUMP;const auto at=p->GetPosition();return {Token(p),{at.x,at.y,at.z},flags};
}
uint32_t Read(void*,const Re3DarkelToken* token,Re3DarkelPed* out){auto* p=Ped(token);if(!p || !out)return 0;*out=Facts(p);return 1;}
bool Point(const Re3DarkelPoint* p){return p && std::isfinite(p->x) && std::isfinite(p->y) && std::isfinite(p->z);}
uint32_t Sight(void*,const Re3DarkelPoint* a,const Re3DarkelPoint* b){return Point(a) && Point(b) && CWorld::GetIsLineOfSightClear(CVector(a->x,a->y,a->z),CVector(b->x,b->y,b->z),true,false,false,true,false,true)?1u:0u;}
float Random(void*,float a,float b){return std::isfinite(a) && std::isfinite(b) && a<=b?CGeneral::GetRandomNumberInRange(a,b):a;}
CAnimBlendAssociation* Association(CPed* p,int id){return p && p->m_rwObject?RpAnimBlendClumpGetAssociation(p->GetClump(),id):nullptr;}
void Fade(CPed* p,int id){if(auto* a=Association(p,id)){a->flags&=~(ASSOC_BLOCK|ASSOC_REPEAT);a->flags|=ASSOC_DELETEFADEDOUT;a->blendDelta=-4.f;}}
uint32_t Choke(void*,const Re3DarkelToken* token,const Re3DarkelAnimation* request)noexcept{try{
 auto* p=Ped(token);if(!p || !p->m_rwObject || !request || request->size<sizeof(*request) || !request->file || !request->block || !request->animation || request->id<0 || !std::isfinite(request->speed) || !std::isfinite(request->blend_speed) || request->speed<=0 || request->blend_speed<=0)return 0;
 auto* block=CAnimManager::GetAnimationBlock(request->block);
 if(!block){
  std::error_code error;if(!std::filesystem::is_regular_file(std::filesystem::u8path(request->file),error))return 0;
  const int file=CFileMgr::OpenFile(request->file,"rb");if(file<=0)return 0;CAnimManager::LoadAnimFile(file,false);CFileMgr::CloseFile(file);block=CAnimManager::GetAnimationBlock(request->block);
 }
 auto* clip=block?CAnimManager::GetAnimation(request->animation,block):nullptr;if(!clip)return 0;
 auto* data=*RPANIMBLENDCLUMPDATA(p->GetClump());if(!data)return 0;
 auto* a=new(std::nothrow) CAnimBlendAssociation;if(!a)return 0;
 a->Init(p->GetClump(),clip);a->animId=request->id;
 for(auto* link=data->link.next;link;link=link->next){auto* old=CAnimBlendAssociation::FromLink(link);if(!old->IsPartial()){old->flags|=ASSOC_DELETEFADEDOUT;old->blendDelta=-request->blend_speed;}}
 a->flags=ASSOC_RUNNING|ASSOC_REPEAT|ASSOC_BLOCK|ASSOC_NOWALK;a->blendAmount=0;a->blendDelta=request->blend_speed;a->speed=request->speed;a->Start(0);data->link.Prepend(&a->link);
 p->SetStoredState();p->SetPedState(PED_PAUSE);p->m_leaveCarTimer=request->leave_car_until;p->SetMoveState(PEDMOVE_STILL);p->SetMoveSpeed(0,0,p->GetMoveSpeed().z);p->m_moved=CVector2D(0,0);return 1;
 }catch(...){return 0;}}
void Action(void*,const Re3DarkelToken* token,uint32_t operation,const Re3DarkelPoint* origin,uint32_t duration,int32_t animation){
 auto* p=Ped(token);if(!p)return;
 switch(operation){
 case RE3_DARKEL_PED_HOLD:p->SetMoveState(PEDMOVE_STILL);p->SetMoveSpeed(0,0,p->GetMoveSpeed().z);break;
 case RE3_DARKEL_PED_FADE:Fade(p,animation);break;
 case RE3_DARKEL_PED_RESTORE:p->RestorePreviousState();p->m_nPedStateTimer=0;break;
 case RE3_DARKEL_PED_RELEASE:p->m_nPedStateTimer=0;p->RestorePreviousState();p->SetMoveState(PEDMOVE_WALK);p->SetMoveAnim();break;
 case RE3_DARKEL_PED_PANIC:if(Point(origin) && duration<=60000){p->SetFlee(CVector2D(origin->x,origin->y),duration);p->bDrawLast=false;p->SetMoveState(PEDMOVE_SPRINT);p->SetMoveAnim();p->SetPedState(PED_ON_FIRE);}break;
 }
}
void Log(void*,const char* message){if(message)debug("%s\n",message);}
const Re3DarkelGasHost host{sizeof(host),1,nullptr,Read,Sight,Random,Choke,Action,Log};
}
const Re3DarkelGasHost* Re3DarkelGasNative(){return &host;}
Re3DarkelToken Re3DarkelPedToken(CPed* ped){return ped && CPools::GetPedPool()?Token(ped):Re3DarkelToken{};}
CPed* Re3DarkelNativePed(const Re3DarkelToken* token){return Ped(token);}
Re3DarkelPed Re3DarkelPedFacts(CPed* ped){return ped && CPools::GetPedPool()?Facts(ped):Re3DarkelPed{};}
void Re3DarkelGasExpose(CPed* ped,const CVector& origin){if(!ped || !CPools::GetPedPool())return;if(const auto* s=Re3CampaignDarkel()){const auto p=Facts(ped);const Re3DarkelPoint at{origin.x,origin.y,origin.z};s->gas_expose(s->user,&host,&p,&at,CTimer::GetTimeInMilliseconds());}}
void Re3DarkelGasUpdate(){if(const auto* s=Re3CampaignDarkel()){if(!s->enabled(s->user) || CCutsceneMgr::IsCutsceneProcessing())s->gas_reset(s->user,&host);else if(!CTimer::GetIsPaused())s->gas_update(s->user,&host,CTimer::GetTimeInMilliseconds());}}
void Re3DarkelGasReset(){if(const auto* s=Re3CampaignDarkel())s->gas_reset(s->user,&host);}
