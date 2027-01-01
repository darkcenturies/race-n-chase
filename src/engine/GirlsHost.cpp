#include "common.h"
#include "GirlsHost.h"
#include "CollectionFeatures.h"
#include "RncPlugin.h"
#include "GirlsService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Script.h"
#include "World.h"
#include "PlayerPed.h"
#include "CivilianPed.h"
#include "Vehicle.h"
#include "Pools.h"
#include "Population.h"
#include "Streaming.h"
#include "ModelIndices.h"
#include "Radar.h"
#include "Timer.h"
#include "Messages.h"
#include "Text.h"
#include "Font.h"
#include "SpecialFX.h"
#include "HudHost.h"
#include "Zones.h"
#include <array>
#include <map>
#include <string>
#include <cstring>
#include <cmath>
#include <memory>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
extern const Re3GirlsHost host;
const Re3GirlsService* Service(){
    static const Re3GirlsService* running=nullptr;
    const bool betaGirls = CollectionFeatures::SessionPolicy("SceneCasting") &&
        CollectionFeatures::FeatureEnabled("StoryGirls");
    if (!betaGirls && running) {
        const auto* previous=running;
        running=nullptr;
        previous->clear(previous->user,&host);
    }
    if (betaGirls) {
        static const auto* shared = [] {
            const auto start=RncPlugin::resolve<const Re3GirlsService*(*)()>("LuigisGirls","Start");
            return start ? start() : nullptr;
        }();
        return running=shared;
    }
    const auto* host=Re3GetModApi(1);if(!host||!host->service)return nullptr;const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));if(!campaign||campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(girls)||!campaign->girls)return nullptr;const auto* api=campaign->girls;return api->size>=sizeof(*api)&&api->version==1?api:nullptr;}
using V=Re3CharacterVector;
CVector Native(V p){return {p.x,p.y,p.z};}V Copy(const CVector& p){return {p.x,p.y,p.z};}bool Finite(V p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
struct Actor{int32 handle=-1;CPed* pointer=nullptr;};std::array<Actor,2> actors;
bool sceneSuspended=false;CVector scenePlayer;
CPed* Ped(unsigned i){if(i>=actors.size())return nullptr;const auto& a=actors[i];auto* pool=CPools::GetPedPool();return pool&&a.handle>=0&&(a.handle>>8)<pool->GetSize()&&pool->GetAt(a.handle)==a.pointer?a.pointer:nullptr;}
Re3GirlsToken Token(CVehicle* car){return car&&CPools::GetVehiclePool()?Re3GirlsToken{CPools::GetVehiclePool()->GetIndex(car),uint64_t(reinterpret_cast<uintptr_t>(car))}:Re3GirlsToken{-1,0};}
CVehicle* Car(const Re3GirlsToken* token){auto* pool=CPools::GetVehiclePool();if(!pool||!token||token->reference<0||(token->reference>>8)>=pool->GetSize())return nullptr;auto* car=pool->GetAt(token->reference);return car&&uint64_t(reinterpret_cast<uintptr_t>(car))==token->identity?car:nullptr;}
void CarFacts(CVehicle* car,Re3GirlsCar& out){out={};out.token=Token(car);if(!car)return;out.valid=car->IsCar()&&car->m_fHealth>0&&car->GetStatus()!=STATUS_WRECKED;out.position=Copy(car->GetPosition());out.speed=car->m_vecMoveSpeed.Magnitude();out.passengers=car->m_nNumPassengers;out.seats=car->m_nNumMaxPassengers;}
void PedFacts(CPed* ped,Re3GirlsPed& out){out={};out.car={-1,0};if(!ped)return;out.flags=RE3_GIRLS_PRESENT;if(!ped->DyingOrDead())out.flags|=RE3_GIRLS_ALIVE;if(ped->m_leader==FindPlayerPed())out.flags|=RE3_GIRLS_FOLLOWING;out.position=Copy(ped->GetPosition());CPhysical* physical=ped;
    if(ped->bInVehicle&&ped->m_pMyVehicle){out.flags|=RE3_GIRLS_IN_CAR;out.car=Token(ped->m_pMyVehicle);physical=ped->m_pMyVehicle;}out.speed=physical->m_vecMoveSpeed.Magnitude();
}
uint32_t ScriptId(CRunningScript* script){const auto begin=reinterpret_cast<uintptr_t>(CTheScripts::ScriptsArray),address=reinterpret_cast<uintptr_t>(script);if(address<begin||address>=begin+sizeof(CTheScripts::ScriptsArray)||(address-begin)%sizeof(CRunningScript))return 0;return uint32_t((address-begin)/sizeof(CRunningScript))+1;}
CRunningScript* Script(uint32_t id){return id&&id<=MAX_NUM_SCRIPTS?&CTheScripts::ScriptsArray[id-1]:nullptr;}
uint32_t ReadMission(void*,uint32_t offset,uint8_t* result,uint32_t size){if(!result||offset>SIZE_MISSION_SCRIPT||size>SIZE_MISSION_SCRIPT-offset)return 0;std::memcpy(result,CTheScripts::ScriptSpace+SIZE_MAIN_SCRIPT+offset,size);return 1;}
uint32_t Active(void*,uint32_t id,uint32_t ip){auto* wanted=Script(id);if(!wanted||ip>=SIZE_MISSION_SCRIPT)return 0;for(auto* s=CTheScripts::pActiveScripts;s;s=s->next)if(s==wanted)return s->m_nIp==SIZE_MAIN_SCRIPT+ip;return 0;}
void Jump(void*,uint32_t id,uint32_t ip){auto* script=Script(id);if(!script||ip>=SIZE_MISSION_SCRIPT)return;script->m_nIp=SIZE_MAIN_SCRIPT+ip;script->m_nWakeTime=0;}
uint32_t Variable(void*,uint32_t offset,int32_t value){if(offset<8||offset+sizeof(value)>uint32_t(CTheScripts::GetSizeOfVariableSpace())||(offset%4))return 0;*CTheScripts::GetPointerToScriptVariable(offset)=value;return 1;}
uint32_t Frame(void*,Re3GirlsFrame* out){if(!out||out->size<sizeof(*out))return 0;Re3GirlsFrame frame{};frame.size=sizeof(frame);frame.now=CTimer::GetTimeInMilliseconds();auto* pool=CPools::GetPedPool();if(pool)for(int i=0;i<pool->GetSize();++i)frame.free_peds+=pool->GetSlot(i)==nullptr;frame.free_cleanup=CTheScripts::MissionCleanUp.m_nCount<=MAX_CLEANUP?MAX_CLEANUP-CTheScripts::MissionCleanUp.m_nCount:0;PedFacts(FindPlayerPed(),frame.player);for(unsigned i=0;i<actors.size();++i)PedFacts(Ped(i),frame.girls[i]);CarFacts(FindPlayerVehicle(),frame.car);*out=frame;return 1;}
uint32_t ReadCar(void*,const Re3GirlsToken* token,Re3GirlsCar* out){if(!out)return 0;auto* car=Car(token);CarFacts(car,*out);return car!=nullptr;}
void Scene(void*,uint32_t operation,const V* position){if(operation==RE3_GIRLS_SCENE_BEGIN&&!sceneSuspended){scenePlayer=FindPlayerCoors();CTimer::Suspend();sceneSuspended=true;}
    else if(operation==RE3_GIRLS_SCENE_LOAD&&position&&Finite(*position))CStreaming::LoadScene(Native(*position));
    else if(operation==RE3_GIRLS_SCENE_END&&sceneSuspended){CStreaming::LoadScene(scenePlayer);CTimer::Resume();sceneSuspended=false;}
}
uint32_t Ground(void*,const V* p,float ceiling,float* z){if(!p||!z||!Finite(*p)||!std::isfinite(ceiling))return 0;bool found=false;*z=CWorld::FindGroundZFor3DCoord(p->x,p->y,ceiling,&found);return found&&std::isfinite(*z);}
bool ModelValid(const Re3GirlsModel& m){return m.special_slot>=0?m.special_slot<=MI_SPECIAL04-MI_SPECIAL01&&m.special_name[0]&&std::memchr(m.special_name,0,sizeof(m.special_name)):m.model>=0&&m.model<MODELINFOSIZE;}
uint32_t Models(void*,const Re3GirlsModel* models,uint32_t count,uint32_t load){if(!models||count>8||!CPools::GetPedPool())return 0;for(unsigned i=0;i<count;++i)if(!ModelValid(models[i]))return 0;
    for(unsigned i=0;i<count;++i){const auto& m=models[i];if(load){if(m.special_slot>=0)CStreaming::RequestSpecialChar(m.special_slot,m.special_name,STREAMFLAGS_DEPENDENCY|STREAMFLAGS_SCRIPTOWNED);else CStreaming::RequestModel(m.model,STREAMFLAGS_SCRIPTOWNED);}else{if(m.special_slot>=0)CStreaming::SetMissionDoesntRequireSpecialChar(m.special_slot);else CStreaming::SetMissionDoesntRequireModel(m.model);}}
    if(!load)return 1;CStreaming::LoadAllRequestedModels(false);for(unsigned i=0;i<count;++i){const auto& m=models[i];if(!(m.special_slot>=0?CStreaming::HasSpecialCharLoaded(m.special_slot):CStreaming::HasModelLoaded(m.model)))return 0;}return 1;
}
uint32_t Spawn(void*,uint32_t index,const Re3GirlsModel* model,const V* at,float heading) try {if(index>=actors.size()||Ped(index)||!model||!ModelValid(*model)||!at||!Finite(*at)||!std::isfinite(heading)||!CPools::GetPedPool()||CTheScripts::MissionCleanUp.m_nCount>=MAX_CLEANUP)return 0;
    const auto type=model->type==RE3_GIRLS_SPECIAL?PEDTYPE_SPECIAL:PEDTYPE_PROSTITUTE;const auto id=model->special_slot>=0?MI_SPECIAL01+model->special_slot:model->model;auto owner=std::make_unique<CCivilianPed>(type,id);auto* ped=owner.get();ped->CharCreatedBy=MISSION_CHAR;ped->bRespondsToThreats=false;ped->bAllowMedicsToReviveMe=false;auto position=Native(*at);ped->SetPosition(position);
    // Match SET_CHAR_HEADING. The first idle update reapplies the pedestrian rotation.
    ped->m_fRotationDest=ped->m_fRotationCur=heading;
    ped->SetHeading(heading);ped->SetIdle();ped->m_nZoneLevel=CTheZones::GetLevelFromPosition(&position);CWorld::Add(ped);++CPopulation::ms_nTotalMissionPeds;actors[index]={CPools::GetPedPool()->GetIndex(ped),owner.release()};CTheScripts::MissionCleanUp.AddEntityToList(actors[index].handle,CLEANUP_CHAR);return 1;
}catch(...){return 0;}
void Action(void*,uint32_t index,uint32_t operation){if(index>=actors.size())return;auto* ped=Ped(index);if(operation==RE3_GIRLS_RELEASE){if(ped){CTheScripts::MissionCleanUp.RemoveEntityFromList(actors[index].handle,CLEANUP_CHAR);CTheScripts::CleanUpThisPed(ped);}actors[index]={};return;}if(!ped)return;
    if(operation==RE3_GIRLS_FOLLOW){if(auto* player=FindPlayerPed())ped->SetObjective(OBJECTIVE_SET_LEADER,player);}
    else if(operation==RE3_GIRLS_RETRY){ped->ClearLeader();ped->ClearObjective();}
    else if(operation==RE3_GIRLS_LEAVE){ped->ClearLeader();if(ped->bInVehicle&&ped->m_pMyVehicle)ped->SetObjective(OBJECTIVE_LEAVE_CAR,ped->m_pMyVehicle);}
}
int32_t Blip(void*,int32_t actor,const V* position,uint32_t colour,uint32_t scale){int32_t handle=-1;if(actor>=0){if(!Ped(actor))return -1;handle=CRadar::SetEntityBlip(BLIP_CHAR,actors[actor].handle,colour,BLIP_DISPLAY_BOTH);}else if(position&&Finite(*position))handle=CRadar::SetCoordBlip(BLIP_COORD,Native(*position),colour,BLIP_DISPLAY_BLIP_ONLY);if(handle!=-1)CRadar::ChangeBlipScale(handle,scale);return handle;}
void ClearBlip(void*,int32_t handle){if(handle!=-1&&CRadar::GetActualBlipArrayIndex(handle)>=0)CRadar::ClearBlip(handle);}
void Message(void*,const char* text,uint32_t duration,uint32_t clear) noexcept{try{if(!text||strlen(text)>=255)return;static std::map<std::string,std::array<wchar,256>> storage;auto row=storage.try_emplace(text);if(row.second)AsciiToUnicode(text,row.first->second.data());if(clear)CMessages::ClearThisPrint(row.first->second.data());else CMessages::AddMessageJumpQ(row.first->second.data(),duration,1);}catch(...){}}
void Marker(void*,const Re3GirlsMarker* marker){if(!marker||!Finite(marker->position)||!std::isfinite(marker->radius)||marker->radius<=0||marker->radius>100)return;auto at=Native(marker->position);Gta2kPlaceObjectiveMarkerSet(marker->id,MARKERTYPE_CYLINDER,at,marker->radius,marker->r,marker->g,marker->b,marker->a,marker->period,marker->pulse,0);}
const Re3GirlsHost host{sizeof(host),nullptr,ReadMission,Active,Jump,Variable,Frame,ReadCar,Scene,Ground,Models,Spawn,Action,Blip,ClearBlip,Message,Marker};
}
bool Re3GirlsCommand(CRunningScript* script){const auto* api=Service();if(!api||!script)return false;Re3GirlsScript fact{};fact.size=sizeof(fact);fact.id=ScriptId(script);fact.ip=script->m_nIp>=SIZE_MAIN_SCRIPT?script->m_nIp-SIZE_MAIN_SCRIPT:UINT32_MAX;fact.mission=script->m_bIsMissionScript;fact.main_size=CTheScripts::MainScriptSize;fact.mission_flag=CTheScripts::OnAMissionFlag;fact.mission_count=CTheScripts::NumberOfMissionScripts;memcpy(fact.name,script->m_abScriptName,sizeof(script->m_abScriptName));return api->command(api->user,&fact,&host)!=0;}
void Re3GirlsUpdate(){const auto* api=Service();if(api)api->update(api->user,&host);}
void Re3GirlsReset(){const auto* api=Service();if(api)api->clear(api->user,&host);else for(unsigned i=0;i<actors.size();++i)Action(nullptr,i,RE3_GIRLS_RELEASE);Scene(nullptr,RE3_GIRLS_SCENE_END,nullptr);}
void Re3GirlsDraw(){const auto* api=Service();if(api)api->draw(api->user,&host);}
