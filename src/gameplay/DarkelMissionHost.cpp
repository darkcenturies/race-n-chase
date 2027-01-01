#include "common.h"
#include "DarkelHost.h"
#include "DarkelMissionHost.h"
#include "Pickups.h"
#include "User.h"
#include "Hud.h"
#include "CollectionFeatures.h"
#include "ModData.h"
#include "DarkelSceneHost.h"
#include "TrainerHost.h"
#include "DarkelWeaponHost.h"
#include "DarkelRewardHost.h"
#include "Darkel.h"
#include "World.h"
#include "PlayerPed.h"
#include "PlayerInfo.h"
#include "Wanted.h"
#include "Pools.h"
#include "CivilianPed.h"
#include "Automobile.h"
#include "Population.h"
#include "CarCtrl.h"
#include "Script.h"
#include "Streaming.h"
#include "ModelInfo.h"
#include "VehicleModelInfo.h"
#include "ModelIndices.h"
#include "FileLoader.h"
#include "PedType.h"
#include "AnimManager.h"
#include "Radar.h"
#include "Timer.h"
#include "Pad.h"
#include "Replay.h"
#include "CutsceneMgr.h"
#include "Game.h"
#include "Zones.h"
#include "Collision.h"
#include "ColPoint.h"
#include "WaterLevel.h"
#include "WeaponInfo.h"
#include "Camera.h"
#include "DMAudio.h"
#include "SpecialFX.h"
#include "Messages.h"
#include "Text.h"
#include "OnscreenTimer.h"
#include "ColModel.h"
#include "PathFind.h"
#include <array>
#include <map>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <limits>
#include <new>
namespace {
using Point=Re3DarkelPoint;using Token=Re3DarkelToken;
bool modelReady=false;int registeredModel=-1;std::array<char,24> registeredName{};
std::vector<Token> owned;
uint32 claimedOffset=0;
struct Inventory {
 std::array<CWeapon,WEAPONTYPE_TOTAL_INVENTORY_WEAPONS> weapons;
 Token player{};int current=0,selected=0,maximum=0,population=0;eWeaponType stored=WEAPONTYPE_UNIDENTIFIED;uint64_t lease=0;
} inventory;
uint64_t inventorySequence=0;
const Re3DarkelMissionService* Service(){const auto*d=Re3CampaignDarkel();if(!d || !d->missions)return nullptr;const auto*s=d->missions;return s->size>=sizeof(*s) && s->version==1?s:nullptr;}
bool Finite(const Point*p){return p && std::isfinite(p->x) && std::isfinite(p->y) && std::isfinite(p->z);}
CVector Native(const Point&p){return CVector(p.x,p.y,p.z);}
Point Copy(const CVector&p){return {p.x,p.y,p.z};}
Token CarToken(CVehicle*c){return {CPools::GetVehicleRef(c),RE3_DARKEL_CAR,uint64_t(reinterpret_cast<uintptr_t>(c))};}
CVehicle* Vehicle(const Token*t){auto*pool=CPools::GetVehiclePool();if(!t || !t->identity || t->kind!=RE3_DARKEL_CAR || t->reference<0 || !pool || (t->reference>>8)>=pool->GetSize())return nullptr;auto*c=CPools::GetVehicle(t->reference);return uint64_t(reinterpret_cast<uintptr_t>(c))==t->identity?c:nullptr;}
bool Same(const Token&a,const Token&b){return a.identity && a.reference==b.reference && a.kind==b.kind && a.identity==b.identity;}
bool Supported(){return modelReady && CTheScripts::OnAMissionFlag>0 && CTheScripts::OnAMissionFlag+4<SIZE_MAIN_SCRIPT && CTheScripts::OnAMissionFlag%4==0;}
template<class P>int Free(P*p){int n=0;if(p)for(int i=0;i<p->GetSize();++i)n+=p->GetSlot(i)==nullptr;return n;}
uint32_t Frame(void*,Re3DarkelMissionFrame*out){
 if(!out || out->size<sizeof(*out))return 0;*out={};out->size=sizeof(*out);out->now=CTimer::GetTimeInMilliseconds();auto*p=FindPlayerPed();if(p)out->player=Re3DarkelPedFacts(p);if(auto*c=FindPlayerVehicle())out->vehicle=CarToken(c);
 if(Supported())out->flags|=RE3_DM_SUPPORTED;if(CTheScripts::IsPlayerOnAMission())out->flags|=RE3_DM_MISSION;
 if(CTheScripts::bAlreadyRunningAMissionScript)out->flags|=RE3_DM_SCRIPT;if(CDarkel::FrenzyOnGoing())out->flags|=RE3_DM_FRENZY;
 if(CReplay::IsPlayingBack())out->flags|=RE3_DM_REPLAY;if(CCutsceneMgr::IsCutsceneProcessing())out->flags|=RE3_DM_CUTSCENE;
 if(CTimer::GetIsPaused())out->flags|=RE3_DM_PAUSED;if(CPad::GetPad(0)->DisablePlayerControls)out->flags|=RE3_DM_CONTROLS;
 if(CWorld::Players[CWorld::PlayerInFocus].m_WBState==WBSTATE_PLAYING)out->flags|=RE3_DM_PLAYING;
 if(CPad::GetPad(0)->GetCharJustDown('E') || CPad::GetPad(0)->HornJustDown())out->flags|=RE3_DM_ACTION;
 if(Re3TrainerIsOpen())out->flags|=RE3_DM_TRAINER;
 if(CPad::GetPad(0)->GetHorn())out->flags|=RE3_DM_HORN;
 out->wanted=p && p->m_pWanted?p->m_pWanted->GetWantedLevel():0;out->free_peds=Free(CPools::GetPedPool());out->free_cars=Free(CPools::GetVehiclePool());
 for(const auto&b:CRadar::ms_RadarTrace)out->free_blips+=!b.m_bInUse;out->frenzy_passed=CDarkel::ReadStatus()==KILLFRENZY_PASSED;return 1;
}
uint32_t Ped(void*,const Token*t,Re3DarkelPed*out){auto*p=Re3DarkelNativePed(t);if(!p || !out)return 0;*out=Re3DarkelPedFacts(p);return 1;}
uint32_t Car(void*,const Token*t,Re3DarkelCar*out){auto*c=Vehicle(t);if(!c || !out)return 0;*out={CarToken(c),Copy(c->GetPosition()),c->m_vecMoveSpeed.Magnitude(),c->m_fHealth,0};if(c->GetStatus()==STATUS_WRECKED)out->flags|=RE3_DM_WRECKED;if(c->m_bSirenOrAlarm)out->flags|=RE3_DM_SIREN;return 1;}
uint32_t Surface(void*,const Point*at,float up,float down,Point*out,float*normal,float*water){
 if(!Finite(at) || !out || !normal || !water || !std::isfinite(up) || !std::isfinite(down) || up<0 || down<0 || up>1000 || down>1000)return 0;CColPoint hit{};CEntity*entity=nullptr;
 if(!CWorld::ProcessVerticalLine(Native(*at)+CVector(0,0,up),at->z-down,hit,entity,true,false,false,true,false,false,nullptr))return 0;
 *out=Copy(hit.point);*normal=hit.normal.z;float level=0;*water=CWaterLevel::GetWaterLevel(at->x,at->y,hit.point.z,&level,true)?level:-std::numeric_limits<float>::infinity();return 1;
}
uint32_t Sphere(void*,const Point*at,float radius,uint32_t moving){return Finite(at) && std::isfinite(radius) && radius>0 && radius<100 && !CWorld::TestSphereAgainstWorld(Native(*at),radius,nullptr,true,moving!=0,moving!=0,true,moving!=0,false)?1u:0u;}
uint32_t Sight(void*,const Point*a,const Point*b){return Finite(a) && Finite(b) && CWorld::GetIsLineOfSightClear(Native(*a),Native(*b),true,false,false,true,false,false)?1u:0u;}
uint32_t Road(void*,const Point*at,float search,Point*out){if(!Finite(at) || !out || !std::isfinite(search) || search<=0 || search>1000)return 0;auto top=Native(*at);top.z=CWorld::FindGroundZForCoord(at->x,at->y)+1;const int node=ThePaths.FindNodeClosestToCoors(top,PATH_CAR,search,true,true);if(node<0)return 0;*out=Copy(ThePaths.m_pathNodes[node].GetPosition());return 1;}
struct TimePause{TimePause(){CTimer::Suspend();}~TimePause(){CTimer::Resume();}};
void LoadScene(void*,const Point*at){if(Finite(at)){TimePause pause;CStreaming::LoadScene(Native(*at));}}
int32_t Model(void*,uint32_t role){switch(role){case RE3_DM_BUSINESSMAN1:return MI_B_MAN1;case RE3_DM_BUSINESSMAN2:return MI_B_MAN2;case RE3_DM_BUSINESSMAN3:return MI_B_MAN3;case RE3_DM_ICECREAM:return MI_MRWHOOP;case RE3_DM_COMPACT:return MI_MANANA;case RE3_DM_FBICAR:return MI_FBICAR;case RE3_DM_TANK:return MI_RHINO;case RE3_DM_ROCKET:return CWeaponInfo::GetWeaponInfo(WEAPONTYPE_ROCKETLAUNCHER)->m_nModelId;case RE3_DM_GRENADE:return CWeaponInfo::GetWeaponInfo(WEAPONTYPE_GRENADE)->m_nModelId;default:return -1;}}
uint32_t LoadModel(void*,int32_t model){if(model<0 || model>=MODELINFOSIZE || !CModelInfo::GetModelInfo(model))return 0;if(CStreaming::HasModelLoaded(model))return 1;if(!CStreaming::ms_aInfoForModel[model].GetCdSize())return 0;TimePause pause;CStreaming::RequestModel(model,0);CStreaming::LoadAllRequestedModels(false);return CStreaming::HasModelLoaded(model)?1u:0u;}
uint32_t SpawnPed(void*,int32_t model,const Point*at,const Point*walk,Token*out)noexcept{try{
 if(!Finite(at) || !out || (walk && !Finite(walk)) || model<0 || model>=MODELINFOSIZE || !CPools::GetPedPool() || Free(CPools::GetPedPool())<1)return 0;
 auto*info=CModelInfo::GetModelInfo(model);if(!info || info->GetModelType()!=MITYPE_PED || !CStreaming::HasModelLoaded(model))return 0;
 owned.reserve(owned.size()+1);auto*p=new CCivilianPed(PEDTYPE_CIVMALE,model);p->CharCreatedBy=MISSION_CHAR;p->bRespondsToThreats=walk==nullptr;p->bAllowMedicsToReviveMe=false;
 const auto position=Native(*at);p->SetPosition(position);p->m_nZoneLevel=CTheZones::GetLevelFromPosition(&position);CWorld::Add(p);++CPopulation::ms_nTotalMissionPeds;
 if(walk){p->SetObjective(OBJECTIVE_GOTO_AREA_ON_FOOT,Native(*walk),2.f);p->SetMoveState(PEDMOVE_WALK);}else p->SetWanderPath(-1);
 *out=Re3DarkelPedToken(p);owned.push_back(*out);return 1;
 }catch(...){return 0;}}
bool Ground(Point&at,const Re3DarkelPlacement&p){Point hit{};float normal=0,water=0;if(!Surface(nullptr,&at,p.ground_up,p.ground_down,&hit,&normal,&water) || normal<p.normal_min || std::abs(hit.z-at.z)>p.floor_drift || water>hit.z)return false;auto clearance=hit;clearance.z+=1;if(!Sphere(nullptr,&clearance,.5f,1))return false;at=hit;at.z+=1;return true;}
uint32_t SpawnCarWithCreator(int32_t model,const Point*at,const Re3DarkelPlacement*p,Token*out)noexcept{try{
 if(!Finite(at) || !p || !out || !CPools::GetVehiclePool() || Free(CPools::GetVehiclePool())<1 || model<0 || model>=MODELINFOSIZE || p->spiral_trials<2 || p->spiral_trials>256 || p->column_step<.1f || p->column_step>10 || p->column_radius<=0 || p->spiral_radius<0 || p->spiral_radius>100 || (p->flags&~31u))return 0;
 const float values[]={p->ground_up,p->ground_down,p->floor_drift,p->normal_min,p->spiral_radius,p->column_step,p->column_radius,p->normal_footprint,p->max_floor_difference};for(float v:values)if(!std::isfinite(v))return 0;
 auto*info=CModelInfo::GetModelInfo(model);if(!info || info->GetModelType()!=MITYPE_VEHICLE || static_cast<CVehicleModelInfo*>(info)->m_vehicleType!=VEHICLE_TYPE_CAR || !CStreaming::HasModelLoaded(model))return 0;
 Point centre=*at;if(p->flags&RE3_DM_NEAREST_ROAD){if(!std::isfinite(p->road_search)||!std::isfinite(p->road_max_distance)||p->road_search<=0||p->road_search>10000||p->road_max_distance<0||p->road_max_distance>1000)return 0;LoadScene(nullptr,at);if(!Road(nullptr,at,p->road_search,&centre))return 0;const float dx=centre.x-at->x,dy=centre.y-at->y;if(dx*dx+dy*dy>p->road_max_distance*p->road_max_distance)return 0;LoadScene(nullptr,&centre);}
 owned.reserve(owned.size()+1);auto*c=new CAutomobile(model,(p->flags&RE3_DM_AMBIENT_CAR)?RANDOM_VEHICLE:MISSION_VEHICLE);bool placed=false;const auto box=c->GetColModel()->boundingBox;
 for(uint32_t trial=0;trial<p->spiral_trials && !placed;++trial){const float angle=float(trial*137%360)*.01745329252f,offset=p->spiral_radius*std::sqrt(float(trial)/float(p->spiral_trials-1));Point candidate{centre.x+std::cos(angle)*offset,centre.y+std::sin(angle)*offset,centre.z};if(!Ground(candidate,*p))continue;
  const float floor=candidate.z-1;candidate.z=floor+c->GetDistanceFromCentreOfMassToBaseOfModel();c->SetPosition(Native(candidate));const bool tunnel = CollectionFeatures::StoryDarkel() && model == MI_MRWHOOP && p->spiral_radius == 0;
  c->SetHeading(tunnel ? PI : HALFPI);
  c->PlaceOnRoadProperly();bool clear=true;
  for(float x=box.min.x+.2f;x<=box.max.x && clear;x+=p->column_step)for(float y=box.min.y+.2f;y<=box.max.y && clear;y+=p->column_step){const auto column=c->GetMatrix()*CVector(x,y,0);CColPoint hit{};CEntity*entity=nullptr;
   if(!CWorld::ProcessVerticalLine(column+CVector(0,0,3),floor-2,hit,entity,true,false,false,true,false,false,nullptr) || hit.normal.z<p->normal_footprint || std::abs(hit.point.z-floor)>p->max_floor_difference){clear=false;break;}
   for(float z=floor+.6f;z<c->GetPosition().z+box.max.z+.2f;z+=p->column_step)if(CWorld::TestSphereAgainstWorld(CVector(column.x,column.y,z),p->column_radius,nullptr,true,true,true,true,true,false)){clear=false;break;}
  }placed=clear;
 }
 if(!placed){delete c;return 0;}c->SetStatus(STATUS_ABANDONED);c->m_nDoorLock=CARLOCK_UNLOCKED;c->bEngineOn=false;if(p->flags&RE3_DM_BULLET_PROOF)c->bBulletProof=true;if(p->flags&RE3_DM_FIRE_PROOF)c->bFireProof=true;if(p->flags&RE3_DM_FIXED_COLOUR){c->m_currentColour1=p->colour1;c->m_currentColour2=p->colour2;}CWorld::Add(c);*out=CarToken(c);owned.push_back(*out);return 1;
 }catch(...){return 0;}}
uint32_t SpawnCar(void*,int32_t model,const Point*at,const Re3DarkelPlacement*p,Token*out)noexcept{return SpawnCarWithCreator(model,at,p,out);}
void Remove(void*,const Token*t){if(!t)return;auto found=std::find_if(owned.begin(),owned.end(),[&](const Token&x){return Same(x,*t);});if(found==owned.end())return;
 if(t->kind==RE3_DARKEL_PED){if(auto*p=Re3DarkelNativePed(t)){CWorld::Remove(p);delete p;}if(CPopulation::ms_nTotalMissionPeds)--CPopulation::ms_nTotalMissionPeds;}
 else if(auto*c=Vehicle(t)){
  if(CollectionFeatures::StoryDarkel() && c->GetModelIndex()==MI_MRWHOOP && c->GetStatus()==STATUS_WRECKED)
   CTheScripts::CleanUpThisVehicle(c);
  else if(FindPlayerVehicle()==c){if(c->IsCar())static_cast<CAutomobile*>(c)->m_bombType=CARBOMB_NONE;c->m_bSirenOrAlarm=false;CTheScripts::CleanUpThisVehicle(c);}else{CWorld::Remove(c);delete c;}}
 owned.erase(found);
}
void BlowUp(void*,const Token*t,const Token*creator){auto*c=Vehicle(t);auto*p=Re3DarkelNativePed(creator);if(c && c->IsCar() && p)static_cast<CAutomobile*>(c)->BlowUpCar(p);}
int32_t Blip(void*,const Token*t,const Point*at,uint32_t contact){
 int free=0;for(const auto&b:CRadar::ms_RadarTrace)free+=!b.m_bInUse;if(!free)return -1;
 if(t){
  auto*c=Vehicle(t);
  const int id=c?CRadar::SetEntityBlip(BLIP_CAR,t->reference,RADAR_TRACE_YELLOW,BLIP_DISPLAY_BOTH):-1;
  if(id>=0 && CollectionFeatures::StoryDarkel())CRadar::ChangeBlipScale(id,3);
  return id;
 }
 if(!Finite(at))return -1;const int id=CRadar::SetCoordBlip(BLIP_COORD,Native(*at),contact?RADAR_TRACE_CYAN:RADAR_TRACE_YELLOW,contact?BLIP_DISPLAY_BLIP_ONLY:BLIP_DISPLAY_BOTH);
 if(contact && id>=0)CRadar::SetBlipSprite(id,RADAR_SPRITE_DARKEL);
 else if(id>=0 && CollectionFeatures::StoryDarkel())CRadar::ChangeBlipScale(id,3);
 return id;
}
void ClearBlip(void*,int32_t id){if(id>=0 && uint16(id)<NUMRADARBLIPS && CRadar::GetActualBlipArrayIndex(id)>=0)CRadar::ClearBlip(id);}
void Marker(void*,const Re3DarkelMarker*m){if(m && Finite(&m->position) && std::isfinite(m->size) && m->size>0 && m->size<100)C3dMarkers::PlaceMarkerSet(m->id,MARKERTYPE_CYLINDER,Native(m->position),m->size,m->r,m->g,m->b,m->a,m->period,m->pulse,0);}
uint64_t TakeInventory(void*){auto*p=FindPlayerPed();if(!p || inventory.lease)return 0;std::copy(std::begin(p->m_weapons),std::end(p->m_weapons),inventory.weapons.begin());inventory.player=Re3DarkelPedToken(p);inventory.current=p->m_currentWeapon;inventory.selected=p->m_nSelectedWepSlot;inventory.maximum=p->m_maxWeaponTypeAllowed;inventory.stored=p->m_storedWeapon;inventory.population=CPopulation::m_AllRandomPedsThisType;if(++inventorySequence==0)++inventorySequence;inventory.lease=inventorySequence;return inventory.lease;}
void RestoreInventory(void*,uint64_t lease){if(!lease || lease!=inventory.lease)return;CPopulation::m_AllRandomPedsThisType=inventory.population;auto*p=FindPlayerPed();
 if(p && Same(Re3DarkelPedToken(p),inventory.player) && !p->DyingOrDead() && CWorld::Players[CWorld::PlayerInFocus].m_WBState==WBSTATE_PLAYING){const int model=CWeaponInfo::GetWeaponInfo(p->GetWeapon()->m_eWeaponType)->m_nModelId;if(model>=0)p->RemoveWeaponModel(model);std::copy(inventory.weapons.begin(),inventory.weapons.end(),std::begin(p->m_weapons));p->m_currentWeapon=inventory.current;p->m_nSelectedWepSlot=inventory.selected;p->m_maxWeaponTypeAllowed=inventory.maximum;p->m_storedWeapon=inventory.stored;p->ClearWeaponTarget();p->MakeChangesForNewWeapon(inventory.current);}inventory.lease=0;
}
uint32_t Flag(void*,uint32_t acquire){if(acquire){if(!Supported() || claimedOffset || CTheScripts::bAlreadyRunningAMissionScript || CTheScripts::IsPlayerOnAMission())return 0;claimedOffset=CTheScripts::OnAMissionFlag;*CTheScripts::GetPointerToScriptVariable(claimedOffset)=1;return 1;}if(claimedOffset && Supported() && CTheScripts::OnAMissionFlag==claimedOffset && !CTheScripts::bAlreadyRunningAMissionScript){auto*value=CTheScripts::GetPointerToScriptVariable(claimedOffset);if(*value==1)*value=0;}claimedOffset=0;return 1;}
std::map<std::string,std::array<wchar,256>> messages;
void Message(void*,uint32_t operation,const char* text,uint32_t duration,int32_t style)noexcept{try{
 if(!text || std::strlen(text)>=256 || duration>600000)return;
 if(operation==RE3_DM_RESULT){
  auto* line=TheText.Get(text);
  const auto& rules=ModData::Rows("missions");
  if(CollectionFeatures::StoryDarkel() && std::any_of(rules.begin(),rules.end(),
      [text](const auto& r){return r.size()==2 && r[0]=="result-no-amount" && r[1]==text;})){
   static wchar title[128];
   size_t i=0;
   while(i<127 && line[i] && line[i]!='$' && !(line[i]=='~' && line[i+1]=='1')){title[i]=line[i];++i;}
   while(i && title[i-1]==' ')--i;
   title[i]=0;
   line=title;
  }
  CMessages::AddBigMessage(line,duration,style);return;
 }
 auto inserted=messages.try_emplace(text);if(inserted.second)AsciiToUnicode(text,inserted.first->second.data());auto*value=inserted.first->second.data();
 if(operation==RE3_DM_CLEAR_MESSAGE)CMessages::ClearThisPrint(value);else if(operation==RE3_DM_BIG_MESSAGE)CMessages::AddBigMessage(value,duration,style);else if(operation==RE3_DM_MESSAGE)CMessages::AddMessageJumpQ(value,duration,style);
 }catch(...){}}
void Sound(void*,uint32_t role){if(role<=RE3_DM_SOUND_FAIL)DMAudio.PlayFrontEndSound(role==RE3_DM_SOUND_START?SOUND_RAMPAGE_START:role==RE3_DM_SOUND_PASS?SOUND_RAMPAGE_PASSED:SOUND_RAMPAGE_FAILED,0);}
void PlayerAction(void*,uint32_t operation,int32_t value,const Point*point){auto*p=FindPlayerPed();if(!p)return;
 if(operation==RE3_DM_CLOSE_TRAINER){Re3TrainerClose();return;}
 if(operation==RE3_DM_GIVE_GRENADE && value>=0 && value<=9999){p->GiveWeapon(WEAPONTYPE_GRENADE,value);p->SetCurrentWeapon(WEAPONTYPE_GRENADE);}
 else if(operation==RE3_DM_WANTED && value>=0 && value<=6)p->SetWantedLevel(value);
 else if(operation==RE3_DM_TELEPORT && Finite(point)){TimePause pause;const auto at=Native(*point);CGame::currLevel=CTheZones::GetLevelFromPosition(&at);CCollision::SortOutCollisionAfterLoad();p->Teleport(at);p->SetMoveSpeed(0,0,0);TheCamera.RestoreWithJumpCut();}
}
void Frenzy(void*,uint32_t start,uint32_t duration,uint32_t count,const int32_t*models,uint32_t modelCount){if(!start){CDarkel::ResetOnPlayerDeath();CDarkel::Init();return;}if(!models || modelCount!=3 || duration>600000 || count>1000)return;CDarkel::StartFrenzy(WEAPONTYPE_ROCKETLAUNCHER,duration,count,models[0],nullptr,models[1],models[2],-3,true,false);}
#include "BetaDarkelRewards.inc"
void Reward(void*,int32_t job){
    if (CollectionFeatures::StoryDarkel()) {
        StoryRewards::grant(job);
        StoryRewards::queuePage(job);
        return;
    }
    StoryRewards::alternateGrant(job);
}
Re3DarkelMissionHost host{sizeof(host),1,nullptr,Frame,Ped,Car,Surface,Sphere,Sight,Road,LoadScene,Model,LoadModel,SpawnPed,SpawnCar,Remove,BlowUp,Blip,ClearBlip,Marker,TakeInventory,RestoreInventory,Flag,Message,Sound,PlayerAction,Frenzy,Re3DarkelSceneAvailable,Re3DarkelSceneStart,Re3DarkelSceneState,Re3DarkelSceneStop,Reward};
}
const Re3DarkelMissionHost* Re3DarkelMissionNative(){return &host;}
// The PC ice cream job is already in both supported Story scripts. Let the
// native interpreter handle the part between entering the van and the result.
// Never start the Diablo phone thread or run its cash / progress epilogue.
#include "FileMgr.h"
namespace {
namespace VanJob {
struct Lease {
    int index, offset, end, entry, check, failed, passed, ped, reserve, vehicle;
    uint32 crc;
    int mode, area, first, limit, car;
    int markers[2], actors[4];
    bool Read() {
        bool script=false, globals=false;
        for (const auto& row:ModData::Rows("missions")) {
            if (row.empty()) continue;
            if (row[0]=="van") {
                if (script || row.size()!=12) return false;
                size_t i=1;
                for (auto v:{&index,&offset,&end,&entry,&check,&failed,&passed})
                    if (!ModData::Integer(row[i++],*v)) return false;
                const auto* hex=row[i].data();
                const auto r=std::from_chars(hex,hex+row[i].size(),crc,16);
                if (row[i++].size()!=8 || r.ec!=std::errc{} || r.ptr!=hex+8) return false;
                for (auto v:{&ped,&reserve,&vehicle})
                    if (!ModData::Integer(row[i++],*v)) return false;
                script=true;
            } else if (row[0]=="van-locals") {
                if (globals || row.size()!=12) return false;
                size_t i=1;
                for (auto v:{&mode,&area,&first,&limit,&car,&markers[0],&markers[1],
                             &actors[0],&actors[1],&actors[2],&actors[3]})
                    if (!ModData::Integer(row[i++],*v) || *v<8 || *v%4 || *v>SIZE_MAIN_SCRIPT) return false;
                globals=true;
            }
        }
        if (!script || !globals || index<0 || index>=MAX_NUM_MISSION_SCRIPTS-1 ||
            index+1>=CTheScripts::NumberOfMissionScripts || offset<0 ||
            !(offset<entry && entry<check && check<failed && failed<passed && passed<end) ||
            end-offset>SIZE_MISSION_SCRIPT || ped<MI_PLAYER || ped>MI_LAST_PED ||
            reserve<1 || reserve>256 || vehicle<MI_FIRST_VEHICLE || vehicle>=MODELINFOSIZE ||
            mode>=first || area>=first || mode==area || first>=limit ||
            limit>CTheScripts::GetSizeOfVariableSpace()) return false;
        for (int key:{car,markers[0],markers[1],actors[0],actors[1],actors[2],actors[3]})
            if (key<first || key>=limit) return false;
        return true;
    }
} lease;
using Block=std::vector<uint8>;
Block program;
CRunningScript thread;
bool active;
struct Variables {
    int32 mode, area;
    std::vector<int32> locals;
    void exchange() {
        std::swap(mode, *CTheScripts::GetPointerToScriptVariable(lease.mode));
        std::swap(area, *CTheScripts::GetPointerToScriptVariable(lease.area));
        for (size_t i=0; i<locals.size(); ++i)
            std::swap(locals[i], *CTheScripts::GetPointerToScriptVariable(lease.first + int(i)*4));
    }
    int32& at(int key) { return locals[(key-lease.first)/4]; }
} vars;

// Mirror the host's mission-flow scratch lease. Restore even on early return,
// including the two shared scratch globals and all phone-job handle slots.
struct Scope {
    Block saved;
    Scope() : saved(program.size()) {
        auto slot = CTheScripts::ScriptSpace + SIZE_MAIN_SCRIPT;
        std::memcpy(saved.data(), slot, saved.size());
        std::memcpy(slot, program.data(), program.size());
        vars.exchange();
    }
    ~Scope() {
        vars.exchange();
        std::memcpy(CTheScripts::ScriptSpace + SIZE_MAIN_SCRIPT, saved.data(), saved.size());
    }
};

bool load() {
    if(!lease.Read() || CTheScripts::MultiScriptArray[lease.index]!=lease.offset ||
       CTheScripts::MultiScriptArray[lease.index+1]!=lease.end) return false;
    program.resize(lease.end-lease.offset);
    const auto path = std::string(CFileMgr::GetRootDirName())+"data\\main.scm";
    auto file=std::fopen(path.c_str(),"rb");
    if(!file) return false;
    const bool ok=std::fseek(file,lease.offset,SEEK_SET)==0 &&
        std::fread(program.data(),1,program.size(),file)==program.size();
    std::fclose(file);
    if(!ok) return false;
    uint32 crc=~0u;
    for(uint8 byte : program) {
        crc^=byte;
        for(int bit=0;bit<8;++bit) crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    return ~crc==lease.crc;
}
}
}

bool BetaVanBegin() {
    using namespace VanJob;
    if(active || CTheScripts::bAlreadyRunningAMissionScript || !load()) return false;
    if(!LoadModel(nullptr,lease.ped)) return false;
    // STORE_CAR_PLAYER_IS_IN uses the campaign's shared StoreVehicleIndex
    // outside a mission thread. Bind our own van without changing that slot.
    auto* van=FindPlayerVehicle();
    if(!van || van->GetModelIndex()!=lease.vehicle) return false;
    vars={};
    vars.locals.resize((lease.limit-lease.first)/4);
    vars.at(lease.car)=CPools::GetVehiclePool()->GetIndex(van);
    for(int key : lease.markers) vars.at(key)=-1;
    for(int key : lease.actors) vars.at(key)=-1;
    thread.Init();
    thread.SetIP(SIZE_MAIN_SCRIPT+(lease.entry-lease.offset));
    active=true;
    return true;
}

int BetaVanTick(uint32 now) {
    using namespace VanJob;
    if(!active || CTheScripts::bAlreadyRunningAMissionScript) return -1;
    if(thread.m_nWakeTime && int32(now-thread.m_nWakeTime)<0) return 0;
    Scope scope;
    for(int n=0; n<256; ++n){
        if(thread.m_nIp<SIZE_MAIN_SCRIPT || thread.m_nIp-SIZE_MAIN_SCRIPT>=program.size()) return -1;
        const int ip=lease.offset+int(thread.m_nIp-SIZE_MAIN_SCRIPT);
        if(ip==lease.passed) return 1;
        if(ip<lease.entry || ip>=lease.failed) return -1;
        if(ip==lease.check && (!LoadModel(nullptr,lease.ped) || Free(CPools::GetPedPool())<lease.reserve)) return -1;
        if(thread.ProcessOneCommand()) return 0;
    }
    return -1;
}

void BetaVanEnd() {
    using namespace VanJob;
    if(!active) return;
    active=false;
    for(int key : lease.markers) ClearBlip(nullptr,vars.at(key));
    for(int key : lease.actors){
        if(vars.at(key)<0 || !CPools::GetPedPool()) continue;
        auto p=CPools::GetPedPool()->GetAt(vars.at(key));
        if(p) CTheScripts::CleanUpThisPed(p);
    }
}

// Only the parked van needs an establishing shot. Never lock input.
// Any movement hands the view back, even on the first frame.
namespace {
struct StoryShot {
    CVector source, focus;
    uint32 start = 0, duration = 0;
    bool active = false;
    bool ownsView() const {
        return TheCamera.WhoIsInControlOfTheCamera == CAMCONTROL_SCRIPT &&
               TheCamera.m_bLookingAtVector &&
               (TheCamera.m_vecFixedModeSource - source).MagnitudeSqr() < .0001f &&
               (TheCamera.m_vecFixedModeVector - focus).MagnitudeSqr() < .0001f;
    }
};
StoryShot storyShot;
}

bool BetaDarkelStory() { return CollectionFeatures::StoryDarkel(); }
void BetaEndShot() {
    if (!storyShot.active) return;
    storyShot.active = false;
    if (storyShot.ownsView() && !CCutsceneMgr::IsCutsceneProcessing() && !CReplay::IsPlayingBack()) {
        TheCamera.RestoreWithJumpCut();
        TheCamera.SetCameraDirectlyBehindForFollowPed_CamOnAString();
    }
}

bool BetaShotActive() { return storyShot.active; }
bool BetaHoldShot(uint32 now) {
    if (!storyShot.active) return false;
    auto* pad = CPad::GetPad(0);
    if (!storyShot.ownsView() || CCutsceneMgr::IsCutsceneProcessing() ||
        now-storyShot.start >= storyShot.duration || pad->NewState.CheckForInput() ||
        pad->GetCharJustDown(' ') || pad->GetLeftMouseJustDown()) {
        BetaEndShot();
        return false;
    }
    return true;
}

void BetaStartShot(int job, Re3DarkelPoint subject, uint32 now) {
    if (!BetaDarkelStory() || CReplay::IsPlayingBack() ||
        CCutsceneMgr::IsCutsceneProcessing() ||
        TheCamera.WhoIsInControlOfTheCamera != CAMCONTROL_GAME) return;
    // Same heading handoff as SET_PLAYER_HEADING. The briefing leaves the
    // player facing the side wall. Face down the tunnel before returning control.
    auto* player = FindPlayerPed();
    if (!player || player->bInVehicle) return;
    auto& shot = storyShot;
    bool configured=false;
    for (const auto& row : ModData::Rows("missions")) {
        int selected,duration;
        float heading;
        if ((row.size()!=4 && row.size()!=8) || row[0]!="briefing" ||
            !ModData::Integer(row[1],selected) || selected!=job ||
            !ModData::Number(row[2],heading) || std::abs(heading)>2*PI ||
            !ModData::Integer(row[3],duration) || duration<0 || duration>60000) continue;
        if (duration) {
            float x,dy,z,focus;
            if (row.size()!=8 || !ModData::Number(row[4],x) || !ModData::Number(row[5],dy) ||
                !ModData::Number(row[6],z) || !ModData::Number(row[7],focus) ||
                std::abs(x)>4096 || std::abs(dy)>100 || std::abs(z)>4096 || std::abs(focus)>4096) continue;
            shot.source=CVector(x,subject.y+dy,z);
            shot.focus=CVector(subject.x,subject.y,focus);
        }
        player->m_fRotationDest = player->m_fRotationCur = heading;
        player->SetHeading(heading);
        TheCamera.SetCameraDirectlyBehindForFollowPed_CamOnAString();
        if (!duration) return;
        shot.duration=duration;
        configured=true;
        break;
    }
    if (!configured) return;
    if (!CWorld::GetIsLineOfSightClear(shot.source, shot.focus, true,false,false,true,false,false))
        return;
    TheCamera.SetCamPositionForFixedMode(shot.source, CVector(0,0,0));
    TheCamera.TakeControlNoEntity(shot.focus, JUMP_CUT, CAMCONTROL_SCRIPT);
    shot.start = now;
    shot.active = true;
}

#include "CollectionDarkelSwitch.inc"
void Re3DarkelRegisterModel(){
 CollectionDarkelAccess scope;
 modelReady=false;registeredModel=-1;registeredName={};const auto*s=Service();Re3DarkelPedModel definition{};definition.size=sizeof(definition);
 if(!s||!s->contact_model||!s->contact_model(s->user,&definition)||definition.size<sizeof(definition)||definition.model<MI_PLAYER||definition.model>MI_LAST_PED)return;
 // LoadPedObject uses 24-byte sscanf fields. Validate copied tokens and their
 // native domains before invoking it; an unknown ped type calls Error().
 auto token=[](const char(&name)[24]){const auto*end=static_cast<const char*>(std::memchr(name,0,sizeof(name)));if(!end||end==name)return false;for(auto*c=name;c!=end;++c)if(!((*c>='A'&&*c<='Z')||(*c>='a'&&*c<='z')||(*c>='0'&&*c<='9')||*c=='_'))return false;return true;};
 if(!token(definition.name)||!token(definition.texture)||!token(definition.ped_type)||!token(definition.stats)||!token(definition.animation))return;
 constexpr const char* types[]={"PLAYER1","PLAYER2","PLAYER3","PLAYER4","CIVMALE","CIVFEMALE","COP","GANG1","GANG2","GANG3","GANG4","GANG5","GANG6","GANG7","GANG8","GANG9","EMERGENCY","FIREMAN","CRIMINAL","SPECIAL","PROSTITUTE"};
 bool type=false,stats=false,animation=false;for(const auto*name:types)type|=std::strcmp(definition.ped_type,name)==0;
 for(const auto*entry:CPedStats::ms_apPedStats){if(!entry)return;stats|=std::strcmp(definition.stats,entry->m_name)==0;}
 for(int i=0;i<NUM_ANIM_ASSOC_GROUPS;++i){const auto*name=CAnimManager::GetAnimGroupName(AssocGroupId(i));if(name)animation|=std::strcmp(definition.animation,name)==0;}
 if(!type||!stats||!animation)return;
 auto*info=CModelInfo::GetModelInfo(definition.model);
 if(!info){char row[160];const int length=std::snprintf(row,sizeof(row),"%d %s %s %s %s %s %x",definition.model,definition.name,definition.texture,definition.ped_type,definition.stats,definition.animation,definition.cars);if(length<=0||length>=int(sizeof(row)))return;CFileLoader::LoadPedObject(row);}
 info=CModelInfo::GetModelInfo(definition.model);modelReady=info&&info->GetModelType()==MITYPE_PED&&!std::strcmp(info->GetModelName(),definition.name);
 if(modelReady){registeredModel=definition.model;std::copy(std::begin(definition.name),std::end(definition.name),registeredName.begin());}
}
bool BetaSwitchDarkel(bool enabled){
    extern bool BetaDarkelInstalled();
    if (!BetaDarkelInstalled()) return false;
    CollectionFeatures::DarkelRequested() = enabled;
    UpdateCollectionDarkel();
    return CollectionFeatures::DarkelRequested() == enabled;
}
void Re3DarkelUpdate(){UpdateCollectionDarkel();Re3DarkelGasUpdate();if(const auto*s=Service()){Re3DarkelMissionStatus status{};status.size=sizeof(status);s->status(s->user,&host,&status);StoryRewards::update(status.completed,status.active!=0);Re3DarkelWeaponsUpdate(status.completed);Re3DarkelRewardsUpdate();s->update(s->user,&host);}}
void Re3DarkelReset(){StoryRewards::reset();CollectionDarkelAccess scope;Re3DarkelSceneStop();Re3DarkelGasReset();Re3DarkelRewardsReset();if(const auto*s=Service())s->reset(s->user,&host);Re3DarkelWeaponsReset();suspendedDarkelInventory={};while(!owned.empty()){const auto token=owned.back();Remove(nullptr,&token);}RestoreInventory(nullptr,inventory.lease);Flag(nullptr,0);}
void Re3DarkelPrepareSave(){StoryRewards::reset();Re3DarkelGasReset();Re3DarkelCancelJarThrow();Re3DarkelWeaponsPrepareSave();if(const auto*s=Service())s->clear(s->user,&host);auto*info=registeredModel>=0?CModelInfo::GetModelInfo(registeredModel):nullptr;if(modelReady&&info&&info->GetModelType()==MITYPE_PED&&!std::strcmp(info->GetModelName(),registeredName.data())&&info->GetNumRefs()==0)CStreaming::RemoveModel(registeredModel);}
void Re3DarkelSaveProgress(const char*filename){CollectionDarkelAccess scope;const auto*d=Re3CampaignDarkel();const auto*s=Service();if(!d || !s)return;Re3DarkelMissionStatus status{};status.size=sizeof(status);s->status(s->user,&host,&status);const Re3DarkelProgress progress{sizeof(progress),status.completed,Re3DarkelWeaponAmmo(RE3_DW_JAR),Re3DarkelWeaponAmmo(RE3_DW_LAUNCHER),int32_t(Re3DarkelSelectedWeapon())};auto snapshot=progress;
 if(!scope.previous || !Re3DarkelWeapons()){snapshot.jars=suspendedDarkelInventory.jars;snapshot.rockets=suspendedDarkelInventory.rockets;snapshot.selection=suspendedDarkelInventory.selection;}
 d->save_progress(d->user,filename,&snapshot);}
void Re3DarkelLoadProgress(const char*filename){CollectionDarkelAccess scope;const auto*d=Re3CampaignDarkel();const auto*s=Service();if(!d || !s)return;Re3DarkelProgress progress{};progress.size=sizeof(progress);d->load_progress(d->user,filename,&progress);s->load_completed(s->user,progress.completed);if(scope.previous && Re3DarkelWeapons())Re3DarkelLoadWeaponAmmo(progress.jars,progress.rockets,progress.selection);else suspendedDarkelInventory={progress.jars,progress.rockets,uint32_t(progress.selection)};}
void Re3DarkelPedKilled(CPed*victim,int weapon){if(victim)if(const auto*s=Service()){const auto token=Re3DarkelPedToken(victim);s->killed(s->user,&token,weapon==WEAPONTYPE_EXPLOSION,CReplay::IsPlayingBack());}}
void Re3DarkelCarDestroyed(CAutomobile*car,CEntity*culprit){if(car && CPools::GetVehiclePool())if(const auto*s=Service()){const auto token=CarToken(car);s->destroyed(s->user,&token,culprit && (culprit==FindPlayerPed() || culprit==FindPlayerVehicle()),CReplay::IsPlayingBack());}}
uint32_t Re3DarkelSpawnRewardCar(int32_t model,const Point*at,const Re3DarkelPlacement*p,Token*out){if(!p || !(p->flags&RE3_DM_AMBIENT_CAR) || !LoadModel(nullptr,model) || !Finite(at) || !SpawnCarWithCreator(model,at,p,out))return 0;auto found=std::find_if(owned.begin(),owned.end(),[&](const Token&t){return Same(t,*out);});if(found!=owned.end())owned.erase(found);return 1;}
uint32_t Re3DarkelSpawnActivityCar(int32_t model,const Point*at,const Re3DarkelPlacement*p,Token*out){return Re3DarkelSpawnRewardCar(model,at,p,out);}
bool StoryDarkelCountActive() {
    const auto* service = Service();
    if (!service) return false;
    Re3DarkelMissionStatus status{};
    status.size = sizeof(status);
    service->status(service->user,&host,&status);
    return status.active && status.job == 0;
}
void Re3DarkelTimerDisplay(COnscreenTimer*display){if(!display || display->m_bDisabled || CReplay::IsPlayingBack())return;const auto*s=Service();if(!s)return;auto&e=display->m_sEntries[0];if(e.m_nTimerOffset || e.m_nCounterOffset)return;Re3DarkelMissionStatus status{};status.size=sizeof(status);s->status(s->user,&host,&status);if(!status.timer_active)return;std::snprintf(e.m_bTimerBuffer,sizeof(e.m_bTimerBuffer),"%02u:%02u",status.seconds/60,status.seconds%60);e.m_aTimerText[0]=0;e.m_bTimerProcessed=true;e.m_bCounterProcessed=status.counter_active!=0;if(e.m_bCounterProcessed){std::snprintf(e.m_bCounterBuffer,sizeof(e.m_bCounterBuffer),"%d",status.counter);e.m_aCounterText[0]=0;e.m_nType=COUNTER_DISPLAY_NUMBER;}display->m_bProcessed=true;}
