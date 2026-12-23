#include "common.h"
#include "crossplatform.h"
#include "MissionFlowHost.h"
#include "TrainerHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "DarkelHost.h"
#include "DarkelMissionHost.h"
#include "DarkelMissionService.h"
#include "Script.h"
#include "FileMgr.h"
#include "World.h"
#include "PlayerPed.h"
#include "PlayerInfo.h"
#include "Wanted.h"
#include "Pad.h"
#include "Camera.h"
#include "Draw.h"
#include "Streaming.h"
#include "Collision.h"
#include "ColPoint.h"
#include "Game.h"
#include "Zones.h"
#include "Clock.h"
#include "Timecycle.h"
#include "Weather.h"
#include "Pools.h"
#include "Pickups.h"
#include "Object.h"
#include "Automobile.h"
#include "ModelInfo.h"
#include "Timer.h"
#include "VehicleModelInfo.h"
#include "Text.h"
#include "Radar.h"
#include "Frontend.h"
#include "main.h"
#include <array>
#include <algorithm>
#include <cstring>
#include <vector>
#include <map>
#include <string>
#include <memory>
#include <codecvt>
#include <locale>
#include <cmath>
extern RwUInt32 gGameState;
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
uint32_t Re3DarkelSpawnActivityCar(int32_t,const Re3DarkelPoint*,const Re3DarkelPlacement*,Re3DarkelToken*);
namespace {
using Point=Re3DarkelPoint;using Token=Re3DarkelToken;
std::map<CRunningScript*,uint64_t> threads;uint64_t sequence=0,vmLease=0;std::unique_ptr<CRunningScript> vm;
uint64_t Next(){if(++sequence==0)++sequence;return sequence;}
Point Copy(const CVector&p){return {p.x,p.y,p.z};}CVector Native(const Point&p){return CVector(p.x,p.y,p.z);}
bool Finite(const Point*p){return p&&std::isfinite(p->x)&&std::isfinite(p->y)&&std::isfinite(p->z);}
CRunningScript* Thread(uint64_t token){if(!token)return nullptr;for(auto*p=CTheScripts::pActiveScripts;p;p=p->next){const auto found=threads.find(p);if(found!=threads.end()&&found->second==token)return p;}return nullptr;}
uint32_t Frame(void*,Re3MissionFlowFrame*out){if(!out||out->size<sizeof(*out))return 0;*out={};out->size=sizeof(*out);out->flags=RE3_MF_SUPPORTED;out->now=CTimer::GetTimeInMilliseconds();out->on_mission_offset=CTheScripts::OnAMissionFlag;out->hour=CClock::GetHours();if(gGameState==GS_PLAYING_GAME)out->flags|=RE3_MF_PLAYING;if(FrontEndMenuManager.m_bWantToRestart)out->flags|=RE3_MF_RESTART;if(FrontEndMenuManager.m_bWantToLoad)out->flags|=RE3_MF_LOAD;
 if(auto*p=FindPlayerPed()){out->flags|=RE3_MF_PLAYER;if(p->IsPedInControl())out->flags|=RE3_MF_CONTROLLED;out->player=Copy(p->GetPosition());out->heading=p->m_fRotationCur;out->foot_offset=p->GetDistanceFromCentreOfMassToBaseOfModel();}out->icon_opening=RADAR_SPRITE_EIGHT;out->icon_weapon=RADAR_SPRITE_WEAPON;out->icon_darkel=RADAR_SPRITE_DARKEL;out->icon_el=RADAR_SPRITE_EL;out->icon_ice=RADAR_SPRITE_ICE;return 1;
}
uint32_t Global(void*,uint32_t offset,int32_t*out){if(!out||offset<8||offset>SIZE_MAIN_SCRIPT-4||offset%4)return 0;std::memcpy(out,CTheScripts::ScriptSpace+offset,4);return 1;}
uint32_t ThreadAlive(void*,uint64_t id){return Thread(id)?1u:0u;}
uint32_t ThreadStart(void*,uint32_t root){if(root>=SIZE_MAIN_SCRIPT||!CTheScripts::pIdleScripts)return 0;return CTheScripts::StartNewScript(root)?1u:0u;}
void ThreadWake(void*,uint64_t id,uint32_t time){if(auto*t=Thread(id))t->m_nWakeTime=time;}
uint32_t ObjectExists(void*,int32_t handle){auto*pool=CPools::GetObjectPool();return handle>=0&&pool&&(handle>>8)<pool->GetSize()&&pool->GetAt(handle)?1u:0u;}
uint32_t BlipExists(void*,int32_t handle){return uint16(handle)<NUMRADARBLIPS&&CRadar::GetActualBlipArrayIndex(handle)>=0?1u:0u;}
int32_t ResolveModel(void*,int32_t id){if(id<0){if(id<=-MAX_NUM_USED_OBJECTS)return -1;id=CTheScripts::UsedObjectArray[-id].index;}return id>=0&&id<MODELINFOSIZE&&CModelInfo::GetModelInfo(id)?id:-1;}
uint32_t LoadModel(void*,int32_t id){if(id<0||id>=MODELINFOSIZE||!CModelInfo::GetModelInfo(id))return 0;CStreaming::RequestModel(id,0);CStreaming::LoadAllRequestedModels(false);return CStreaming::HasModelLoaded(id)?1u:0u;}
uint64_t VmBegin(void*)noexcept{try{if(vm)return 0;vm=std::make_unique<CRunningScript>();vm->Init();return vmLease=Next();}catch(...){vm.reset();vmLease=0;return 0;}}
uint32_t VmExecute(void*,uint64_t lease,const uint8_t*bytes,uint32_t size){if(!vm||!lease||lease!=vmLease||!bytes||size<2||size>512)return 0;
 struct Scratch{std::array<uint8_t,512> saved;Scratch(){std::memcpy(saved.data(),CTheScripts::ScriptSpace+SIZE_MAIN_SCRIPT,saved.size());}~Scratch(){std::memcpy(CTheScripts::ScriptSpace+SIZE_MAIN_SCRIPT,saved.data(),saved.size());}}scratch;
 std::memcpy(CTheScripts::ScriptSpace+SIZE_MAIN_SCRIPT,bytes,size);vm->SetIP(SIZE_MAIN_SCRIPT);vm->ProcessOneCommand();return 1;
}
void VmEnd(void*,uint64_t lease){if(lease&&lease==vmLease){vm.reset();vmLease=0;}}
void Pause(void*,uint32_t paused){if(paused)CTimer::Suspend();else CTimer::Resume();}
void Action(void*,uint32_t action){if(action==RE3_MF_RESTART_GAME){FrontEndMenuManager.m_bWantToLoad=false;FrontEndMenuManager.m_bFirstTime=false;FrontEndMenuManager.m_bWantToRestart=true;}
 else if(action==RE3_MF_CLOSE_TRAINER)Re3TrainerClose();
 else if(action==RE3_MF_CLEAR_MISSION){const auto offset=CTheScripts::OnAMissionFlag;if(offset>=8&&offset<=SIZE_MAIN_SCRIPT-4&&offset%4==0)*CTheScripts::GetPointerToScriptVariable(offset)=0;}
 else if(action==RE3_MF_RESTORE_CONTROL){if(auto*p=FindPlayerPed()){p->SetWantedLevel(0);p->ClearObjective();p->SetPedState(PED_IDLE);p->SetIdle();p->SetMoveState(PEDMOVE_STILL);p->SetMoveSpeed(0,0,0);p->SetTurnSpeed(0,0,0);}CPad::GetPad(0)->DisablePlayerControls=0;TheCamera.m_WideScreenOn=false;TheCamera.RestoreWithJumpCut();TheCamera.Fade(0,FADE_IN);}
}
void Teleport(void*,const Point*at,float heading,uint32_t clear){auto*p=FindPlayerPed();if(!p||!Finite(at)||!std::isfinite(heading))return;p->Teleport(Native(*at));p->m_fRotationCur=p->m_fRotationDest=heading;if(clear){p->SetMoveSpeed(0,0,0);p->SetWantedLevel(0);}}
void LoadScene(void*,const Point*at){if(!Finite(at))return;auto position=Native(*at);CGame::currLevel=CTheZones::GetLevelFromPosition(&position);CCollision::SortOutCollisionAfterLoad();CStreaming::LoadScene(position);CStreaming::LoadAllRequestedModels(false);}
uint32_t Vertical(void*,const Point*top,float bottom,Point*hit,float*normal){if(!Finite(top)||!std::isfinite(bottom)||!hit||!normal)return 0;CColPoint point;CEntity*entity=nullptr;if(!CWorld::ProcessVerticalLine(Native(*top),bottom,point,entity,true,false,false,true,false,false,nullptr))return 0;*hit=Copy(point.point);*normal=point.normal.z;return 1;}
uint32_t Sphere(void*,const Point*at,float radius){return Finite(at)&&std::isfinite(radius)&&radius>0&&radius<10&&!CWorld::TestSphereAgainstWorld(Native(*at),radius,nullptr,true,false,false,true,false,false)?1u:0u;}
uint32_t Pickup(void*,int32_t handle,Point*out){if(!out||uint16(handle)>=NUMPICKUPS||CPickups::GetActualPickupIndex(handle)<0)return 0;const auto&p=CPickups::aPickUps[uint16(handle)];if(p.m_eType==PICKUP_NONE)return 0;*out=Copy(p.m_vecPos);return 1;}
uint32_t ActivityVehicle(void*,int32_t model,int32_t handle,const Point*near,const Re3DarkelPlacement*placement,Point*out){if(!Finite(near)||!placement||!out)return 0;auto*pool=CPools::GetVehiclePool();if(!pool)return 0;CVehicle*car=handle>=0&&(handle>>8)<pool->GetSize()?pool->GetAt(handle):nullptr;if(car&&!car->IsCar())return 0;
 if(!car){if(!LoadModel(nullptr,model))return 0;Token token{};if(!Re3DarkelSpawnActivityCar(model,near,placement,&token))return 0;car=pool->GetAt(token.reference);if(!car)return 0;}*out=Copy(car->GetPosition()+car->GetRight()*3);return 1;}
void Clock(void*,uint32_t hour){if(hour<24)CClock::SetGameClock(hour,0);}
std::string translated;
const char* Translate(void*,const char*key)noexcept{try{if(!key||std::strlen(key)>8)return key;auto*text=TheText.Get(key);if(!text)return key;std::u16string value;for(size_t i=0;text[i]&&i<4096;++i)value.push_back(char16_t(text[i]));translated=std::wstring_convert<std::codecvt_utf8_utf16<char16_t>,char16_t>{}.to_bytes(value);return translated.c_str();}catch(...){return key;}}
void Log(void*,const char*message){if(message)debug("%s\n",message);}
const Re3DarkelMissionService*Darkel(){const auto*d=Re3CampaignDarkel();return d?d->missions:nullptr;}
uint32_t DarkelCount(void*){const auto*d=Re3CampaignDarkel();return d&&d->enabled(d->user)&&Darkel()?5u:0u;}
int32_t DarkelJob(void*,int32_t position){const auto*s=Darkel();return s?s->flow_job(s->user,position):-1;}
const char*DarkelName(void*,int32_t job){const auto*s=Darkel();return s?s->job_name(s->user,job):"";}
uint32_t DarkelCompleted(void*,int32_t job){const auto*s=Darkel();if(!s||job<0||job>=5)return 0;Re3DarkelMissionStatus status{};status.size=sizeof(status);s->status(s->user,Re3DarkelMissionNative(),&status);return (status.completed&(1u<<job))?1u:0u;}
void DarkelCheckpoint(void*,int32_t position){if(const auto*s=Darkel())s->checkpoint(s->user,Re3DarkelMissionNative(),position);}
uint32_t DarkelLocate(void*){const auto*s=Darkel();return s?s->locate(s->user,Re3DarkelMissionNative()):0;}
const char*DarkelStatus(void*){const auto*s=Darkel();return s?s->text(s->user):"";}
void ReloadTimecycle(void*){CTimeCycle::Initialise();CTimeCycle::Update();}
void Rain(void*,float value){if(std::isfinite(value))CWeather::Rain=std::max(0.f,std::min(value,1.f));}
Re3MissionFlowHost host{sizeof(host),1,nullptr,Frame,Global,ThreadAlive,ThreadStart,ThreadWake,ObjectExists,BlipExists,ResolveModel,LoadModel,VmBegin,VmExecute,VmEnd,Pause,Action,Teleport,LoadScene,Vertical,Sphere,Pickup,ActivityVehicle,Clock,Translate,Log,DarkelCount,DarkelJob,DarkelName,DarkelCompleted,DarkelCheckpoint,DarkelLocate,DarkelStatus,ReloadTimecycle,Rain};
}
const Re3MissionFlowService* Re3MissionFlowApi(){const auto*h=Re3GetModApi(1);if(!h||!h->service)return nullptr;const auto*c=static_cast<const Re3CampaignService*>(h->service("gta2k-campaign",1));if(!c||c->size<RE3_CAMPAIGN_BYTES_THROUGH(mission_flow)||!c->mission_flow)return nullptr;const auto*s=c->mission_flow;return s->size>=sizeof(*s)&&s->version==1?s:nullptr;}
const Re3MissionFlowHost* Re3MissionFlowNative(){return &host;}
void Re3MissionFlowRead(int file){const auto*s=Re3MissionFlowApi();if(!s)return;threads.clear();vm.reset();vmLease=0;try{std::vector<uint8_t> bytes;std::array<char,16384> buffer;CFileMgr::Seek(file,0,0);for(;;){const auto n=CFileMgr::Read(file,buffer.data(),buffer.size());if(!n)break;if(n<0||n>int(buffer.size())||bytes.size()+n>8*1024*1024){bytes.clear();break;}bytes.insert(bytes.end(),buffer.data(),buffer.data()+n);}CFileMgr::Seek(file,0,0);s->read(s->user,&host,bytes.data(),uint32_t(bytes.size()));}catch(...){CFileMgr::Seek(file,0,0);s->read(s->user,&host,nullptr,0);}}
void Re3MissionFlowThread(CRunningScript*thread,unsigned root){try{if(!thread)return;const auto id=Next();threads[thread]=id;if(const auto*s=Re3MissionFlowApi())s->thread(s->user,id,root);}catch(...){}}
bool Re3MissionFlowSkipLaunch(int mission){const auto*s=Re3MissionFlowApi();return s&&s->skip_launch(s->user,mission);}
void Re3MissionFlowUpdate(){if(const auto*s=Re3MissionFlowApi())s->update(s->user,&host);}
void Re3MissionFlowAfterFrontend(){if(const auto*s=Re3MissionFlowApi())s->after_frontend(s->user,&host);}
bool Re3MissionFlowSelect(int index,bool travel){const auto*s=Re3MissionFlowApi();return s&&s->select(s->user,&host,index,travel);}
