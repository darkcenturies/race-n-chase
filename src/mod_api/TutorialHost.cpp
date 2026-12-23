#include "common.h"
#include "TutorialHost.h"
#include "TrainerHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Script.h"
#include "FileMgr.h"
#include "Streaming.h"
#include "PlayerPed.h"
#include "Wanted.h"
#include "World.h"
#include "CutsceneMgr.h"
#include "Replay.h"
#include "Pad.h"
#include "Timer.h"
#include "Pickups.h"
#include "CarCtrl.h"
#include "Population.h"
#include "Game.h"
#include "Collision.h"
#include "Zones.h"
#include "Darkel.h"
#include "DMAudio.h"
#include "Font.h"
#include <cstring>
#include <cmath>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3TutorialService* Service(){const auto* h=Re3GetModApi(1);if(!h||!h->service)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(h->service("gta2k-campaign",1));if(!c||c->size<RE3_CAMPAIGN_BYTES_THROUGH(tutorials)||!c->tutorials)return nullptr;const auto* a=c->tutorials;return a->size>=sizeof(*a)&&a->version==1?a:nullptr;}
using V=Re3CharacterVector;CVector Native(V p){return {p.x,p.y,p.z};}V Copy(CVector p){return {p.x,p.y,p.z};}bool Finite(V p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
CRunningScript* mission=nullptr;uint64_t generation=0,identity=0;
uint32_t Frame(void*,Re3TutorialFrame* f){if(!f||f->size<sizeof(*f))return 0;*f={};f->size=sizeof(*f);f->now=CTimer::GetTimeInMilliseconds();f->main_size=CTheScripts::MainScriptSize;f->mission_flag=CTheScripts::OnAMissionFlag;f->missions=CTheScripts::NumberOfMissionScripts;f->controls=CPad::GetPad(0)->DisablePlayerControls;f->launcher_control=PLAYERCONTROL_PLAYERINFO;
 if(auto* p=FindPlayerPed()){f->flags|=RE3_TUT_PLAYER;if(!p->DyingOrDead())f->flags|=RE3_TUT_ALIVE;if(p->bInVehicle)f->flags|=RE3_TUT_VEHICLE;f->position=Copy(p->GetPosition());f->heading=p->m_fRotationCur;f->health=p->m_fHealth;f->armour=p->m_fArmour;if(p->m_pWanted){f->wanted=p->m_pWanted->GetWantedLevel();f->chaos=p->m_pWanted->m_nChaos;f->ignored=p->m_pWanted->m_bIgnoredByCops;f->swat=p->m_pWanted->m_bSwatRequired;}}
 if(CCutsceneMgr::IsCutsceneProcessing())f->flags|=RE3_TUT_CUTSCENE;if(CReplay::IsPlayingBack())f->flags|=RE3_TUT_REPLAY;if(CTheScripts::IsPlayerOnAMission())f->flags|=RE3_TUT_MISSION;if(CTheScripts::bAlreadyRunningAMissionScript)f->flags|=RE3_TUT_SCRIPT;if(CTheScripts::pIdleScripts)f->flags|=RE3_TUT_IDLE;if(CDarkel::FrenzyOnGoing())f->flags|=RE3_TUT_FRENZY;
 f->streaming=CStreaming::ms_disableStreaming;f->cars=CCarCtrl::CarDensityMultiplier;f->peds=CPopulation::PedDensityMultiplier;f->level=CGame::currLevel;
#ifdef MISSION_REPLAY
 f->retry=missionRetryScriptIndex;
#endif
 return 1;}
void Pause(void*,uint32_t value){if(value)CTimer::Suspend();else CTimer::Resume();}
uint32_t Mission(void*,uint32_t index,uint8_t* bytes,uint32_t capacity){if(index+1>=CTheScripts::NumberOfMissionScripts)return 0;const int start=CTheScripts::MultiScriptArray[index],end=CTheScripts::MultiScriptArray[index+1];if(start<0||end<=start||end-start>SIZE_MISSION_SCRIPT)return 0;const auto size=uint32_t(end-start);if(!bytes)return size;if(capacity<size)return 0;const int file=CFileMgr::OpenFile("data/main.scm","rb");if(!file)return 0;CFileMgr::Seek(file,start,0);const auto got=CFileMgr::Read(file,reinterpret_cast<char*>(bytes),size);CFileMgr::CloseFile(file);return got==size?size:0;}
int32_t Global(void*,uint32_t offset){return offset>=8&&offset+4<=uint32_t(CTheScripts::GetSizeOfVariableSpace())&&!(offset%4)?*CTheScripts::GetPointerToScriptVariable(offset):-1;}
void RemovePickup(void*,int32_t handle){if(handle!=-1&&uint16_t(handle)<NUMPICKUPS&&CPickups::GetActualPickupIndex(handle)>=0)CPickups::RemovePickUp(handle);}
int32_t SceneLoad(void*,const V* p,int32_t level){const auto previous=CGame::currLevel;if(!p||!Finite(*p))return previous;auto at=Native(*p);CGame::currLevel=level>=LEVEL_GENERIC&&level<=LEVEL_SUBURBAN?eLevelName(level):CTheZones::GetLevelFromPosition(&at);CCollision::SortOutCollisionAfterLoad();CStreaming::LoadScene(at);return previous;}
uint32_t Ground(void*,const V* p,float ceiling,float* z){if(!p||!z||!Finite(*p)||!std::isfinite(ceiling))return 0;bool found=false;*z=CWorld::FindGroundZFor3DCoord(p->x,p->y,ceiling,&found);return found&&std::isfinite(*z);}
void Teleport(void*,const V* p,float heading,uint32_t clear){auto* player=FindPlayerPed();if(!player||!p||!Finite(*p)||!std::isfinite(heading))return;player->Teleport(Native(*p));player->SetHeading(heading);player->m_fRotationCur=player->m_fRotationDest=heading;if(clear)player->SetMoveSpeed(0,0,0);}
uint64_t Launch(void*,const uint8_t* bytes,uint32_t size,uint32_t index){if(!bytes||!size||size>SIZE_MISSION_SCRIPT||!CTheScripts::pIdleScripts||CTheScripts::bAlreadyRunningAMissionScript||CTheScripts::OnAMissionFlag+4>uint32_t(CTheScripts::GetSizeOfVariableSpace()))return 0;memcpy(CTheScripts::ScriptSpace+SIZE_MAIN_SCRIPT,bytes,size);mission=CTheScripts::StartNewScript(SIZE_MAIN_SCRIPT);if(!mission)return 0;mission->m_bIsMissionScript=mission->m_bMissionFlag=true;CTheScripts::bAlreadyRunningAMissionScript=true;*CTheScripts::GetPointerToScriptVariable(CTheScripts::OnAMissionFlag)=1;identity=++generation;
#ifdef MISSION_REPLAY
 missionRetryScriptIndex=index;
#endif
 return identity;}
uint32_t Alive(void*,uint64_t token){if(!token||token!=identity||!mission)return 0;for(auto* s=CTheScripts::pActiveScripts;s;s=s->next)if(s==mission&&s->m_bIsMissionScript)return 1;mission=nullptr;identity=0;return 0;}
void Fail(void*){CTheScripts::FailCurrentMission=1;}
void Restore(void*,const Re3TutorialFrame* f,uint32_t playerValues){if(!f||f->size<sizeof(*f))return;CStreaming::ms_disableStreaming=f->streaming!=0;CCarCtrl::CarDensityMultiplier=f->cars;CPopulation::PedDensityMultiplier=f->peds;if(auto* p=FindPlayerPed()){if(p->m_pWanted){p->m_pWanted->m_bIgnoredByCops=f->ignored!=0;p->m_pWanted->m_bSwatRequired=f->swat!=0;if(playerValues&&!p->DyingOrDead()){p->m_fHealth=f->health;p->m_fArmour=f->armour;p->SetWantedLevel(f->wanted);p->m_pWanted->m_nChaos=f->chaos;}}}
#ifdef MISSION_REPLAY
 missionRetryScriptIndex=f->retry;
#endif
 }
void Close(void*){Re3TrainerClose();}void Sound(void*,uint32_t passed){DMAudio.PlayFrontEndSound(passed?SOUND_RAMPAGE_PASSED:SOUND_RAMPAGE_START,0);}
void Preview(void*,uint32_t elapsed,uint32_t passed,int32_t limit,int32_t kills,const char* text,const char* completed){if(!text||!completed||strlen(text)>=64||strlen(completed)>=64||limit<0||kills<0)return;wchar message[64]{},success[64]{};AsciiToUnicode(text,message);AsciiToUnicode(completed,success);CDarkel::RenderPreview(elapsed,passed!=0,limit,kills,message,success);}
const Re3TutorialHost host{sizeof(host),nullptr,Frame,Pause,Mission,Global,RemovePickup,SceneLoad,Ground,Teleport,Launch,Alive,Fail,Restore,Close,Sound,Preview};
}
const Re3TutorialHost* Re3TutorialNative(){return &host;}
bool Re3TutorialStart(int kind,bool native){const auto* a=Service();return a&&a->start(a->user,&host,kind,native)!=0;}
void Re3TutorialUpdate(){if(const auto* a=Service())a->update(a->user,&host);}
void Re3TutorialReset(){if(const auto* a=Service()){a->reset(a->user);a->preview_stop(a->user);}mission=nullptr;identity=0;}
bool Re3RampagePreviewStart(){const auto* a=Service();return a&&a->preview_start(a->user,&host)!=0;}
void Re3RampagePreviewDraw(){if(const auto* a=Service())a->preview_draw(a->user,&host);}

void Re3TutorialThread(CRunningScript* thread){if(thread==mission){mission=nullptr;identity=0;}}
