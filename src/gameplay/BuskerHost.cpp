#include "RncPlugin.h"
#include "common.h"
#include "BuskerHost.h"
#include "CollectionFeatures.h"
#include "collection-buskers/val/BuskerModule.h"
#include "collection-buskers/val/OptionalMod.h"
#include "BuskerSoundHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "CivilianPed.h"
#include "PlayerPed.h"
#include "PedType.h"
#include "PlayerInfo.h"
#include "Pools.h"
#include "World.h"
#include "Zones.h"
#include "ModelInfo.h"
#include "ModelIndices.h"
#include "FileLoader.h"
#include "TxdStore.h"
#include "RwHelper.h"
#include "NodeName.h"
#include "CutsceneMgr.h"
#include "Replay.h"
#include "Pad.h"
#include "Timer.h"
#include "ColPoint.h"
#include "WaterLevel.h"
#include "AnimManager.h"
#include "AnimBlendAssociation.h"
#include "RpAnimBlend.h"
#include "Hud.h"
#include "Text.h"
#include "Font.h"
#include "HudHost.h"
#include "SpecialFX.h"
#include <array>
#include <vector>
#include <memory>
#include <filesystem>
#include <cmath>
#include <cstring>
#include <cstdio>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
const Re3BuskerService* Re3BuskerApi(){const auto* host=Re3GetModApi(1);if(!host||!host->service)return nullptr;const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));if(!campaign||campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(buskers)||!campaign->buskers){
    const auto owner = CollectionFeatures::FeatureOwner("StreetMusic");
    if (!*owner || CampaignCollectionState(owner) < 0) return nullptr;
    static const auto* shared = [] {
        using Start = const Re3BuskerService*(*)(const wchar_t*,bool);
        const auto start = RncPlugin::resolve<Start>("StreetMusicians","Start");
        return start ? start(std::filesystem::current_path().c_str(),CollectionFeatures::SessionPolicy("StreetPerformers")) : nullptr;
    }();
    return shared;
}const auto* api=campaign->buskers;return api->size>=sizeof(*api)&&api->version==1?api:nullptr;}
namespace {
using V=Re3CharacterVector;
CVector Native(V p){return {p.x,p.y,p.z};}V Copy(const CVector& p){return {p.x,p.y,p.z};}
bool Finite(V p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
Re3CharacterMatrix Copy(const RwMatrix& m){return {{m.right.x,m.right.y,m.right.z},{m.up.x,m.up.y,m.up.z},{m.at.x,m.at.y,m.at.z},{m.pos.x,m.pos.y,m.pos.z}};}
RwMatrix Native(const Re3CharacterMatrix& m){RwMatrix result;RwMatrixSetIdentity(&result);result.right={m.right.x,m.right.y,m.right.z};result.up={m.up.x,m.up.y,m.up.z};result.at={m.at.x,m.at.y,m.at.z};result.pos={m.position.x,m.position.y,m.position.z};RwMatrixUpdate(&result);return result;}
struct Joint{RwFrame* frame;Re3BuskerJoint fact;};
struct Actor{int32 handle=-1;CPed* pointer=nullptr;std::vector<Joint> joints;};std::array<Actor,4> actors;
CPed* Ped(unsigned index){if(index>=actors.size()||!CPools::GetPedPool())return nullptr;const auto& a=actors[index];if(a.handle<0||(a.handle>>8)>=CPools::GetPedPool()->GetSize())return nullptr;auto* p=CPools::GetPed(a.handle);return p==a.pointer?p:nullptr;}
void Facts(CPed* p,Re3BuskerActor& out){out={};if(!p)return;out.flags=RE3_BUSKER_PRESENT;if(!p->DyingOrDead())out.flags|=RE3_BUSKER_ALIVE;if(p->GetPedState()==PED_IDLE)out.flags|=RE3_BUSKER_IDLE;out.health=p->m_fHealth;out.position=Copy(p->GetPosition());}
RwFrame* Capture(RwFrame* frame,void* data){auto& joints=*static_cast<std::vector<Joint>*>(data);if(joints.size()>=512)return frame;Joint j{frame,{}};const auto* name=GetFrameNodeName(frame);if(name)strncpy(j.fact.name,name,sizeof(j.fact.name)-1);j.fact.bind=Copy(*RwFrameGetMatrix(frame));joints.push_back(j);RwFrameForAllChildren(frame,Capture,data);return frame;}
uint32_t Assets(void*,const Re3BuskerAsset* paths,uint32_t count) try {
    if(!paths||count!=actors.size())return 0;
    for (unsigned i = 0; i < count; ++i) {
        std::error_code error;
        if (!std::filesystem::is_regular_file(paths[i].model, error) ||
            !std::filesystem::is_regular_file(paths[i].texture, error))
            return 0;
        if (auto* existing = CModelInfo::GetModelInfo(MI_BUSKER1 + i)) {
            char name[24];
            std::snprintf(name, sizeof(name), "busker%u", i + 1);
            if (std::strcmp(existing->GetModelName(), name) != 0)
                return 0;
        }
    }
    for (unsigned i = 0; i < count; ++i) {
        const int id = MI_BUSKER1 + i;
        auto* existing = CModelInfo::GetModelInfo(id);
        if (existing && existing->GetRwObject())
            continue;
        if (!existing) {
            char buskerStat[] = "STAT_BUSKER";
            const char* stat = CPedStats::GetPedStatType(buskerStat) == NUM_PEDSTATS
                ? "STAT_STREET_GUY" : buskerStat;
            char line[128];
            std::snprintf(line, sizeof(line), "%d busker%u busker%u CIVMALE %s man 0", id, i + 1, i + 1, stat);
            CFileLoader::LoadPedObject(line);
        }
        char txdName[24];std::snprintf(txdName,sizeof(txdName),"busker%d",i+1);const auto txd=CTxdStore::FindTxdSlot(txdName);if(txd<0)return 0;
        auto* texture=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,paths[i].texture);if(!texture)return 0;const bool loaded=CTxdStore::LoadTxd(txd,texture);RwStreamClose(texture,nullptr);if(!loaded)return 0;
        CTxdStore::AddRef(txd);CTxdStore::PushCurrentTxd();CTxdStore::SetCurrentTxd(txd);
        auto* model=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,paths[i].model);const bool modelLoaded=model&&CFileLoader::LoadClumpFile(model,MI_BUSKER1+i);if(model)RwStreamClose(model,nullptr);CTxdStore::PopCurrentTxd();if(!modelLoaded)return 0;
    }return 1;
}catch(...){return 0;}
uint32_t Ground(void*,const V* p,float up,float down,Re3BuskerGround* out){if(!p||!out||!Finite(*p)||!std::isfinite(up)||!std::isfinite(down)||up<0||down<0||up>100||down>100)return 0;*out={};const auto point=Native(*p);CColPoint ground{};CEntity* hit=nullptr;
    if(!CWorld::ProcessVerticalLine(point+CVector(0,0,up),point.z-down,ground,hit,true,false,false,true,false,false,nullptr))return 1;
    out->found=1;out->model=hit?hit->GetModelIndex():-1;out->surface=ground.surfaceB;out->z=ground.point.z;out->normal_z=ground.normal.z;out->water=CWaterLevel::GetWaterLevel(point.x,point.y,ground.point.z,&out->water_z,true);return 1;
}
uint32_t Blocked(void*,const V* p,float radius){return !p||!Finite(*p)||!std::isfinite(radius)||radius<0||radius>20||CWorld::TestSphereAgainstWorld(Native(*p),radius,nullptr,true,false,false,true,true,false)!=nullptr;}
uint32_t Spawn(void*,uint32_t index,const V* at,float heading,uint32_t reserve,float radius,Re3BuskerActor* result) try {
    if(index>=actors.size()||!at||!result||!Finite(*at)||!std::isfinite(heading)||!std::isfinite(radius)||radius<0||radius>20||Ped(index))return 0;auto* pool=CPools::GetPedPool();if(!pool)return 0;unsigned free=0;for(int i=0;i<pool->GetSize();++i)free+=pool->GetSlot(i)==nullptr;if(free<reserve)return 0;
    auto owner=std::make_unique<CCivilianPed>(PEDTYPE_CIVMALE,MI_BUSKER1+index);auto* ped=owner.get();if(!ped->GetClump())return 0;std::vector<Joint> joints;RwFrameForAllChildren(RpClumpGetFrame(ped->GetClump()),Capture,&joints);
    if(joints.size()>=512)return 0;ped->SetPosition(Native(*at));ped->m_fRotationCur=ped->m_fRotationDest=heading;ped->SetHeading(heading);ped->bKindaStayInSamePlace=true;ped->bAffectedByGravity=false;ped->SetObjective(OBJECTIVE_GUARD_SPOT,Native(*at),radius);ped->SetIdle();
    ped->m_nZoneLevel = CTheZones::GetLevelFromPosition(&ped->GetPosition());
    actors[index].joints=std::move(joints);CWorld::Add(ped);actors[index].handle=CPools::GetPedRef(ped);actors[index].pointer=owner.release();Facts(ped,*result);return 1;
}catch(...){return 0;}
void Change(void*,uint32_t index,uint32_t action,const V* at){if(index>=actors.size())return;auto* ped=Ped(index);if(action==RE3_BUSKER_REMOVE){if(ped){CWorld::Remove(ped);delete ped;}actors[index]={};}
    else if(ped&&action==RE3_BUSKER_GRAVITY)ped->bAffectedByGravity=true;
    else if(ped&&action==RE3_BUSKER_HOLD&&at&&Finite(*at)){ped->SetPosition(Native(*at));ped->m_vecMoveSpeed=CVector(0,0,0);}
}
uint32_t Gesture(void*,uint32_t start,float heading,float blend,float speed){auto* player=FindPlayerPed();if(!player||!player->GetClump())return 0;if(!start){auto* animation=RpAnimBlendClumpGetAssociation(player->GetClump(),ANIM_STD_CHAT);if(animation){animation->flags|=ASSOC_DELETEFADEDOUT;animation->blendDelta=blend;}return 1;}
    if(!std::isfinite(heading)||!std::isfinite(blend)||!std::isfinite(speed)||speed<=0)return 0;auto* animation=CAnimManager::BlendAnimation(player->GetClump(),ASSOCGRP_STD,ANIM_STD_CHAT,blend);if(!animation)return 0;
    animation->flags&=~ASSOC_REPEAT;animation->flags|=ASSOC_FADEOUTWHENDONE|ASSOC_DELETEFADEDOUT;animation->SetCurrentTime(0);animation->speed=speed;player->m_fRotationCur=player->m_fRotationDest=heading;player->SetHeading(heading);return 1;
}
uint32_t Charge(void*,uint32_t amount){if(amount>100000||!FindPlayerPed())return 0;auto& money=CWorld::Players[CWorld::PlayerInFocus].m_nMoney;if(money<int32(amount))return 0;money-=amount;return 1;}
void Help(void*,const char* message,uint32_t force){if(!message||strlen(message)>=255)return;wchar text[256]{};AsciiToUnicode(message,text);CHud::SetHelpMessage(text,force!=0);}
void Marker(void*,const Re3BuskerMarker* p){if(!p||!Finite(p->position)||!std::isfinite(p->radius)||p->radius<=0||p->radius>100)return;auto at=Native(p->position);Gta2kPlaceObjectiveMarkerSet(p->id,MARKERTYPE_CYLINDER,at,p->radius,p->r,p->g,p->b,p->a,p->period,p->pulse,0);}
void Sound(void*,uint32_t action,uint32_t audible,const V* point){if(action==RE3_BUSKER_SOUND_STOP)Re3BuskerAudioStop();else if(action==RE3_BUSKER_SOUND_RESET)Re3BuskerAudioReset();else if(point&&Finite(*point)){if(action==RE3_BUSKER_SOUND_UPDATE)Re3BuskerAudioUpdate(audible!=0,Native(*point));else if(action==RE3_BUSKER_SOUND_THANKS)Re3BuskerThanks(Native(*point));}}
const Re3BuskerHost host{sizeof(host),nullptr,Assets,Ground,Blocked,Spawn,Change,Gesture,Charge,Help,Marker,Sound};
}
void Re3BuskersUpdate(){const auto* api=Re3BuskerApi();if(!api)return;Re3BuskerFrame frame{};frame.size=sizeof(frame);frame.now=CTimer::GetTimeInMilliseconds();auto* p=FindPlayerPed();if(p){frame.player=Copy(p->GetPosition());frame.money=CWorld::Players[CWorld::PlayerInFocus].m_nMoney;if(!p->DyingOrDead()&&!CCutsceneMgr::IsCutsceneProcessing()&&!CReplay::IsPlayingBack()&&!CPad::GetPad(0)->DisablePlayerControls&&!CTimer::GetIsPaused())frame.flags|=RE3_BUSKER_AVAILABLE;if(p->bInVehicle)frame.flags|=RE3_BUSKER_IN_VEHICLE;if(p->bIsStanding)frame.flags|=RE3_BUSKER_STANDING;}for(unsigned i=0;i<actors.size();++i)Facts(Ped(i),frame.actors[i]);api->update(api->user,&frame,&host);}
void Re3BuskersClear(){const auto* api=Re3BuskerApi();if(api)api->clear(api->user,&host,0);else{for(unsigned i=0;i<actors.size();++i)Change(nullptr,i,RE3_BUSKER_REMOVE,nullptr);Re3BuskerAudioStop();}}
void Re3BuskersReset(){const auto* api=Re3BuskerApi();if(api)api->clear(api->user,&host,1);else{Re3BuskersClear();Re3BuskerAudioReset();}}
void Re3BuskersPause(){if(CTimer::GetIsPaused())Re3BuskerAudioStop();}
bool Re3BuskerPose(CPed* ped)
{
    const auto* api = Re3BuskerApi();
    if (!api || !ped) return false;
    try {
        for (unsigned i = 0; i < actors.size(); ++i) {
            if (Ped(i) != ped) continue;
            const auto& joints = actors[i].joints;
            std::vector<Re3BuskerJoint> facts;
            facts.reserve(joints.size());
            for (const auto& joint : joints) facts.push_back(joint.fact);
            std::vector<Re3CharacterMatrix> matrices(joints.size());
            if (!api->pose(api->user, i, Re3BuskerPlaybackNow(), facts.data(), matrices.data(), uint32(matrices.size())))
                return false;
            for (const auto& m : matrices)
                if (!Finite(m.right) || !Finite(m.up) || !Finite(m.at) || !Finite(m.position)) return false;
            for (size_t j = 0; j < joints.size(); ++j) {
                *RwFrameGetMatrix(joints[j].frame) = Native(matrices[j]);
                RwFrameUpdateObjects(joints[j].frame);
            }
            return !joints.empty();
        }
    } catch (...) {}
    return false;
}
bool Re3BuskerLocation(CVector& p){const auto* api=Re3BuskerApi();V point{};if(!api||!api->location(api->user,0,&point))return false;p=Native(point);return true;}
bool Re3BuskerArrival(CVector& p){const auto* api=Re3BuskerApi();V point{};if(!api||!api->location(api->user,1,&point))return false;p=Native(point);return true;}
bool Re3BuskersEnabled(){const auto* api=Re3BuskerApi();return api&&api->enabled(api->user);}
void Re3BuskersConfigure(bool value){const auto* api=Re3BuskerApi();if(api)api->configure(api->user,value);}
