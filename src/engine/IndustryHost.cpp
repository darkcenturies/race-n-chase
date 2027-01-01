#define WITHWINDOWS
#define NOMINMAX
#include "common.h"
#include "CollectionFeatures.h"
#include "IndustryHost.h"
#ifdef RW_D3D11
#include "../../vendor/librw/src/RenderImmediate.h"
namespace { void RetireIndustryArcs(); }
#endif
#include "IndustryPlume.h"
#include "IndustryArc.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "World.h"
#include "PlayerPed.h"
#include "Population.h"
#include "CivilianPed.h"
#include "Automobile.h"
#include "CarCtrl.h"
#include "Pools.h"
#include "Streaming.h"
#include "ModelInfo.h"
#include "VehicleModelInfo.h"
#include "ColPoint.h"
#include "ColLine.h"
#include "Collision.h"
#include "Timer.h"
#include "Clock.h"
#include "CutsceneMgr.h"
#include "Replay.h"
#include "Particle.h"
#include "Camera.h"
#include "Coronas.h"
#include "PointLights.h"
#include "AudioScriptObject.h"
#include "DMAudio.h"
#include "soundlist.h"
#include "RwHelper.h"
#include "Lights.h"
#include "NodeName.h"
#include "Frontend.h"
#include <AL/al.h>
#include <AL/alc.h>
#include <vector>
#include <array>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <string_view>
#include <filesystem>
#include <fstream>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const gta2k::IndustryPolicy& Industrial(){ return gta2k::IndustrySettings(); }
template<class Color> RwRGBA ArcTint(const Color& c,float fade){return {c.r,c.g,c.b,uint8(c.a*fade)};}
RwRGBA ArcGlow(bool textured,float fade){
 const auto& c=Industrial().arcHalo;
 return {c.r,c.g,c.b,uint8((textured?c.a:c.flat)*fade)};
}
struct Slot {int ref=-1;uintptr_t identity=0;uint32_t next=0,wait=0;bool attempted=false,released=false,moving=false,arcProtected=false;};
struct PipeMotion { int model; Re3IndustryPoint from,to; float radius; };
std::vector<PipeMotion> pipeMotion;
std::unordered_set<int> movingPipeModels;
bool pipeModelsRead=false;
static std::string IndustryFile(const char* role,const char* extension){
 const std::string owner=CollectionFeatures::FeatureOwner("Industry");
 const char* stem=ModData::AssetName(role);
 if(owner.empty()||owner=="."||owner==".."||!*stem)return {};
 return "modloader/"+owner+"/world/"+stem+extension;
}
void LoadMovingPipeModels(){
 if(pipeModelsRead)return;
 pipeModelsRead=true;
 const auto prefix=ModData::AssetName("PipePrefix");if(!*prefix)return;
 std::ifstream file(IndustryFile("PipeList",".dat"));
 std::unordered_set<int> loaded;
 std::string model;
 while(file>>model){
  int id=-1;
  if(loaded.size()>=128||model.rfind(prefix,0)!=0||
     !CModelInfo::GetModelInfo(model.c_str(),&id)||!loaded.insert(id).second)return;
 }
 if(file.eof())movingPipeModels=std::move(loaded);
}
std::array<Slot,RE3_INDUSTRY_MAX_RECORDS> slots;uint32_t last=0;
int retainedWorkerModel=-1;
RwTexDictionary* arcDictionary=nullptr;RwTexture* arcTexture=nullptr;RwTexture* featherTexture=nullptr;uint32_t arcLoadRetry=0;
struct Shock {int ref=-1;uint32_t at=0;};std::vector<Shock> shocks;
bool ArcTexture(uint32_t now){
 if(arcTexture)return true;
 if(arcLoadRetry&&int32_t(now-arcLoadRetry)<0)return false;
 arcLoadRetry=now+5000;
 // Own this tiny donor dictionary directly. No global particle override, TXD
 // slot allocation, or the filename LoadTxd overload which loops on missing files.
 const auto path=IndustryFile("ArcDictionary",".txd");if(path.empty())return false;
 auto*stream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,path.c_str());
 if(!stream)return false;
 if(RwStreamFindChunk(stream,rwID_TEXDICTIONARY,nullptr,nullptr))arcDictionary=RwTexDictionaryGtaStreamRead(stream);
 RwStreamClose(stream,nullptr);
 if(arcDictionary){
  arcTexture=RwTexDictionaryFindNamedTexture(arcDictionary,ModData::AssetName("ArcTexture"));
  featherTexture=RwTexDictionaryFindNamedTexture(arcDictionary,ModData::AssetName("ArcFeather"));
 }
 if(arcTexture&&arcTexture->raster)return true;
 if(arcDictionary)RwTexDictionaryDestroy(arcDictionary);
 arcDictionary=nullptr;arcTexture=featherTexture=nullptr;return false;
}
// Log transitions, not every retry. These distinguish missing models, native
// collision rejection and lifecycle culling without requiring a debugger.
std::array<std::string,RE3_INDUSTRY_MAX_RECORDS> actorStatus;
std::array<uint32_t,RE3_INDUSTRY_MAX_RECORDS> actorStatusAt{};
const char* spawnReason="ready";
void Status(uint32_t i,const Re3IndustryActor&a,const char*reason,uint32_t now){
 if(actorStatus[i]==reason || (actorStatusAt[i]&&uint32_t(now-actorStatusAt[i])<5000))return;
 actorStatus[i]=reason;actorStatusAt[i]=now;
 wchar_t exe[32768]{};const auto length=GetModuleFileNameW(nullptr,exe,32768);
 if(length&&length<32768)std::ofstream(std::filesystem::path(exe).parent_path()/"industry-population.log",std::ios::app)
  <<now<<" actor "<<i<<" "<<a.model<<": "<<reason<<'\n';
}
struct Plume {CVector origin;uint32_t born;float phase;bool tower;uint32_t vent=0;gta2k::PlumeProfile profile{};};
std::unordered_map<CParticle*,Plume> plumes;
// Owned outside the savegame script-object pool. Destroy the audio entity
// before resetting this storage; never leave a dangling pointer in DMAudio.
std::array<cAudioScriptObject,RE3_INDUSTRY_MAX_RECORDS> warnings;
void StopWarning(uint32_t i){auto&w=warnings[i];if(AEHANDLE_IS_OK(w.AudioEntity))DMAudio.DestroyLoopingScriptObject(w.AudioEntity);w.Reset();}
enum IndustryVoice { Electrical, Pump, Vent, Relief, VoiceCount };
struct LocalSound {ALuint source=0,buffer=0;};
std::array<LocalSound,VoiceCount> sounds;
void StopSounds(){
 if(!alcGetCurrentContext())return;
 for(const auto& sound:sounds)if(sound.source)alSourceStop(sound.source);
}
void ResetSounds(){
 if(alcGetCurrentContext()){
  StopSounds();
  for(auto& sound:sounds){
   if(sound.source)alDeleteSources(1,&sound.source);
   if(sound.buffer)alDeleteBuffers(1,&sound.buffer);
  }
 }
 sounds={};
}
bool InitSound(IndustryVoice type,LocalSound& sound){
 const auto& hum=Industrial().audioHum;const auto& pump=Industrial().audioPump;const auto& hiss=Industrial().audioHiss;
 constexpr int sampleRate=16000;
 std::array<int16,sampleRate> pcm{};
 float low=0;
 for(int i=0;i<sampleRate;++i){
  const float t=float(i)/sampleRate*2.f*PI;
  const float noise=float(gta2k::ArcHash(i+31u)%4096u)/2048.f-1.f;
  low+=hiss.smoothing*(noise-low);
  float amplitude=0;
  if(type==Electrical)
   amplitude=hum.first*std::sin(hum.fundamental*t)+hum.second*std::sin(2*hum.fundamental*t)+hum.fourth*std::sin(4*hum.fundamental*t)*(1.f-hum.variation+hum.variation*std::sin(hum.rate*t))+hum.eighth*std::sin(8*hum.fundamental*t);
  else if(type==Pump){
   const float stroke=1.f-pump.variation+pump.variation*std::cos(pump.rate*t);
   amplitude=stroke*(pump.first*std::sin(pump.fundamental*t)+pump.second*std::sin(2*pump.fundamental*t)+pump.fourth*std::sin(4*pump.fundamental*t))+pump.noise*low;
  }else{
   const float envelope=type==Relief?std::min(1.f,t*hiss.attack)*std::min(1.f,(2.f*PI-t)*hiss.release):1.f-hiss.variation+hiss.variation*std::sin(hiss.rate*t);
   amplitude=envelope*(hiss.high*(noise-low)+hiss.low*low);
  }
  pcm[i]=int16(std::clamp(amplitude*15000.f,-32767.f,32767.f));
 }
 alGetError();
 alGenBuffers(1,&sound.buffer);
 alBufferData(sound.buffer,AL_FORMAT_MONO16,pcm.data(),ALsizei(sizeof(pcm)),sampleRate);
 alGenSources(1,&sound.source);
 alSourcei(sound.source,AL_BUFFER,sound.buffer);
 alSourcei(sound.source,AL_LOOPING,AL_TRUE);
 alSourcei(sound.source,AL_SOURCE_RELATIVE,AL_TRUE);
 alSourcef(sound.source,AL_ROLLOFF_FACTOR,0);
 if(alGetError()==AL_NO_ERROR)return true;
 if(sound.source)alDeleteSources(1,&sound.source);
 if(sound.buffer)alDeleteBuffers(1,&sound.buffer);
 sound={};
 return false;
}
struct SoundAt {
 float distance=1.e9f,intensity=0;
 CVector position{0,0,0};
 void Offer(const CVector& at,float amount){
  const float d=(at-TheCamera.GetPosition()).Magnitude();
  if(d<distance){position=at;distance=d;intensity=amount;}
 }
};
void PlayLocalSound(IndustryVoice type,const SoundAt& at){
 const auto& r=Industrial().audioRange;
 const float ranges[]={r.arc,r.pump,r.vent,r.relief};
 if(!alcGetCurrentContext())return;
 auto& sound=sounds[type];
 if(at.distance>=ranges[type]||CMenuManager::m_PrefsSfxVolume==0){
  if(sound.source)alSourceStop(sound.source);
  return;
 }
 if(!sound.source&&!InitSound(type,sound))return;
 const auto delta=at.position-TheCamera.GetPosition();
 alSource3f(sound.source,AL_POSITION,DotProduct(delta,TheCamera.GetRight()),0,-std::abs(DotProduct(delta,TheCamera.GetForward())));
 const float fade=1.f-at.distance/ranges[type];
 alSourcef(sound.source,AL_GAIN,fade*fade*at.intensity*float(CMenuManager::m_PrefsSfxVolume)/127.f);
 ALint state=0;
 alGetSourcei(sound.source,AL_SOURCE_STATE,&state);
 if(state!=AL_PLAYING)alSourcePlay(sound.source);
}
uint32_t ShockAge(CPed& ped,uint32_t now){
 const int ref=CPools::GetPedRef(&ped);const auto index=uint32_t(ref)>>8;
 if(index>=shocks.size()||shocks[index].ref!=ref)return UINT32_MAX;
 return now-shocks[index].at;
}
const Re3IndustryService* Service(){
 if (!CollectionFeatures::Industry()||!Industrial().valid) return nullptr;

 const auto*h=Re3GetModApi(1);if(!h||!h->service)return nullptr;
 const auto*c=static_cast<const Re3CampaignService*>(h->service("gta2k-campaign",1));
 if(!c||c->size<RE3_CAMPAIGN_BYTES_THROUGH(industry))return nullptr;
 const auto*s=c->industry;return s&&s->version==1&&s->size>=sizeof(*s)?s:nullptr;
}
CVector V(const Re3IndustryPoint&p){return CVector(p.x,p.y,p.z);}
float IndustryDistance(const CVector&a,const CVector&b){return (a-b).Magnitude();}
CPed* Ped(const Slot&s){auto*pool=CPools::GetPedPool();if(!pool||s.ref<0||(s.ref>>8)>=pool->GetSize())return nullptr;auto*p=CPools::GetPed(s.ref);return uintptr_t(p)==s.identity?p:nullptr;}
CVehicle* Car(const Slot&s){auto*pool=CPools::GetVehiclePool();if(!pool||s.ref<0||(s.ref>>8)>=pool->GetSize())return nullptr;auto*c=CPools::GetVehicle(s.ref);return uintptr_t(c)==s.identity?c:nullptr;}
template<class P>bool Space(P*p){int free=0;if(p)for(int i=0;i<p->GetSize();++i)if(!p->GetSlot(i)&&++free>=12)return true;return false;}
int Model(const char*name,bool car){int id=-1;auto*m=CModelInfo::GetModelInfo(name,&id);if(!m||m->GetModelType()!=(car?MITYPE_VEHICLE:MITYPE_PED))return -1;if(car&&static_cast<CVehicleModelInfo*>(m)->m_vehicleType!=VEHICLE_TYPE_CAR)return -1;return id;}
void ReleaseWorkerModel(){
 if(retainedWorkerModel<0)return;
 CStreaming::SetModelIsDeletable(retainedWorkerModel);
 CStreaming::SetModelTxdIsDeletable(retainedWorkerModel);
 retainedWorkerModel=-1;
}
bool Ready(int id){if(id<0)return false;if(CStreaming::HasModelLoaded(id))return true;CStreaming::RequestModel(id,0);return false;}
bool Floor(CVector&at){
 CColPoint hit{};CEntity*entity=nullptr;
 if(!CWorld::ProcessVerticalLine(at+CVector(0,0,2),at.z-3,hit,entity,true,false,false,true,false,false,nullptr)||hit.normal.z<.85f||std::abs(hit.point.z-at.z)>2)return false;
 at=hit.point;return true;
}
bool Clear(const CVector&at,float r){return !CWorld::TestSphereAgainstWorld(at,r,nullptr,true,true,true,true,true,false);}
void Remove(Slot&s,uint32_t kind,bool shutdown){
 if(s.released){s={};return;}
 if(kind<RE3_INDUSTRY_PARKED){if(auto*p=Ped(s)){CWorld::Remove(p);delete p;}}
 else if(kind<RE3_INDUSTRY_STEAM){if(auto*c=Car(s)){
  // A stolen vehicle belongs to the player. Never remove it or its occupants.
  if(c==FindPlayerVehicle()||c->GetStatus()==STATUS_PLAYER||c->bHasBeenOwnedByPlayer||(!shutdown&&IndustryDistance(c->GetPosition(),FindPlayerCoors())<Industrial().population.vehicle)){s.released=true;return;}
  if(auto*d=c->pDriver){CWorld::Remove(d);delete d;}
  CWorld::Remove(c);delete c;
 }}s={};
}
bool Spawn(Slot&s,const Re3IndustryActor&a){
 const bool vehicle=a.kind>=RE3_INDUSTRY_PARKED;const int model=Model(a.model,vehicle);
 if(model<0){spawnReason="model name/type unavailable";return false;}
 if(!Ready(model)){spawnReason="waiting for streamed model";return false;}
 if(!Space(CPools::GetPedPool())||(vehicle&&!Space(CPools::GetVehiclePool()))){spawnReason="native pool reserve";return false;}
 if(a.kind==RE3_INDUSTRY_TRAFFIC&&!Ready(Model(ModData::AssetName("TrafficDriver"),false))){spawnReason="waiting for driver model";return false;}
 auto at=V(a.points[0]);if(!Floor(at)){spawnReason="native ground ray rejected";return false;}
 if(!Clear(at+CVector(0,0,vehicle?2.8f:1.f),vehicle?2.4f:.5f)){spawnReason="native clearance blocked";return false;}
 if(vehicle){
  auto*c=new CAutomobile(model,RANDOM_VEHICLE);c->SetHeading(a.heading);
  at.z+=c->GetDistanceFromCentreOfMassToBaseOfModel();c->SetPosition(at);c->PlaceOnRoadProperly();
  // Check all four wheel-side support locations before putting the car in world.
  auto*info=static_cast<CVehicleModelInfo*>(CModelInfo::GetModelInfo(model));
  for(int wheel=0;wheel<4;++wheel){CVector local;info->GetWheelPosn(wheel,local);auto q=c->GetMatrix()*local;q.z=at.z-c->GetDistanceFromCentreOfMassToBaseOfModel();if(!Floor(q)){spawnReason="native wheel support rejected";delete c;return false;}}
  c->SetStatus(STATUS_ABANDONED);c->m_nDoorLock=CARLOCK_UNLOCKED;c->bEngineOn=false;CWorld::Add(c);
  if(a.kind==RE3_INDUSTRY_TRAFFIC){c->SetUpDriver();c->SetStatus(STATUS_PHYSICS);c->bEngineOn=true;c->AutoPilot.m_nDrivingStyle=DRIVINGSTYLE_STOP_FOR_CARS;c->AutoPilot.m_nCruiseSpeed=8;}
  s.ref=CPools::GetVehicleRef(c);s.identity=uintptr_t(c);
 }else{
  at.z+=1;auto*p=CPopulation::AddPed(PEDTYPE_CIVMALE,model,at);if(!p)return false;p->SetHeading(a.heading);p->m_fRotationCur=p->m_fRotationDest=a.heading;p->SetIdle();
  if(a.kind==RE3_INDUSTRY_GUARD){
   p->bRespondsToThreats=false;
   p->bKindaStayInSamePlace=true;
  }
  s.ref=CPools::GetPedRef(p);s.identity=uintptr_t(p);
  s.arcProtected=true;
 }
 spawnReason="spawned";s.attempted=true;s.next=a.count>1?1:0;s.wait=CTimer::GetTimeInMilliseconds()+Industrial().populationTime.initial;return true;
}
void Route(Slot&s,const Re3IndustryActor&a,uint32_t now){
 if(a.kind==RE3_INDUSTRY_GUARD){
  if(auto*p=Ped(s);p&&!p->DyingOrDead()){
   const auto station=V(a.points[0])+CVector(0,0,1.f);
   if((p->GetPosition()-station).MagnitudeSqr2D()>.64f){
    p->ClearObjective();p->SetIdle();p->SetMoveState(PEDMOVE_STILL);
    p->Teleport(station);p->SetHeading(a.heading);
    p->m_fRotationCur=p->m_fRotationDest=a.heading;
   }
  }
  return;
 }
 if(a.count<2||s.released)return;
 if(a.kind==RE3_INDUSTRY_TRAFFIC){
  auto*c=Car(s);if(!c||c->GetStatus()==STATUS_WRECKED)return;
  if(c==FindPlayerVehicle()||c->GetStatus()==STATUS_PLAYER||!c->pDriver||c->pDriver->DyingOrDead()){s.released=true;return;}
  if(int32_t(now-s.wait)<0)return;
  const auto goal=V(a.points[s.next]);
  if(IndustryDistance(c->GetPosition(),goal)<4){s.next=(s.next+1)%a.count;s.moving=false;}
  if(!s.moving){c->AutoPilot.m_vecDestinationCoors=V(a.points[s.next]);c->AutoPilot.m_nCarMission=MISSION_GOTOCOORDS_STRAIGHT;c->AutoPilot.m_nAntiReverseTimer=now;s.moving=true;}
 }else if(a.kind<RE3_INDUSTRY_PARKED){
  auto*p=Ped(s);if(!p||p->DyingOrDead()||p->bInVehicle)return;
  // Native threat/fall/combat/reaction animations always take priority.
  if(p->GetPedState()!=PED_IDLE&&p->GetPedState()!=PED_SEEK_POS)return;
  if(s.moving&&IndustryDistance(p->GetPosition(),V(a.points[s.next]))<Industrial().population.arrive){p->ClearObjective();p->SetIdle();s.next=(s.next+1)%a.count;s.wait=now+Industrial().populationTime.rest;s.moving=false;}
  if(!s.moving&&int32_t(now-s.wait)>=0){p->SetObjective(OBJECTIVE_GOTO_AREA_ON_FOOT,V(a.points[s.next]),1.f);p->bUsePedNodeSeek=false;p->SetMoveState(PEDMOVE_WALK);s.moving=true;}
 }
}
}
void Re3IndustryForgetParticle(CParticle*p){plumes.erase(p);}
void Re3IndustryForgetParticles(){plumes.clear();}
bool Re3IndustryOwnsParticle(const CParticle*p){return plumes.find(const_cast<CParticle*>(p))!=plumes.end();}
bool Re3IndustryParticle(CParticle*p,bool& remove){
 const auto it=plumes.find(p);if(it==plumes.end())return false;
 const auto& plume=it->second;
 const float age=float(uint32_t(CTimer::GetTimeInMilliseconds()-plume.born))*.001f;
 if(plume.vent){
  const bool relief=plume.vent==RE3_INDUSTRY_RELIEF;
  const auto& vent=Industrial().vent;
  const float life=relief?vent.relief:vent.duration;
  if(age>=life){remove=true;return true;}
  const float strength=relief?1.f:vent.strength;
  const float t=age/life;
  p->m_vecPosition=plume.origin+CVector(std::sin(plume.phase)*t*vent.sway,-age*strength*vent.drift,age*strength*(vent.rise+age));
  p->m_fSize=(vent.size+age*vent.growth)*strength;
  p->m_nAlpha=uint8(vent.alpha*std::min(age/vent.birth,1.f)*(1.f-t));
  p->m_nColorIntensity=255;
  return true;
 }
 // Alpha may be zero during the gentle birth/distance fade. Lifetime owns
 // removal; using alpha here would kill every newly faded-in particle.
 if(age>=plume.profile.life){remove=true;return true;}
 const auto sample=gta2k::SampleIndustryPlume(plume.tower,age,plume.phase,plume.profile);
 p->m_vecPosition=plume.origin+CVector(sample.x,sample.y,sample.z);
 p->m_fSize=sample.size;p->m_nAlpha=uint8(std::clamp(sample.alpha*gta2k::IndustryPlumeDistanceFade((TheCamera.GetPosition()-plume.origin).Magnitude()),0.f,255.f));p->m_nColorIntensity=255;
 p->m_nRotation=int(plume.phase*180.f/PI+age*Industrial().plume.rotation)%360;
 return true;
}
namespace {
// Claude's body-part atomics use +X along the part and Z across it.
int ShockAtlasCell(RpAtomic* atomic){
 auto* frame=RpAtomicGetFrame(atomic);
 const char* node=frame?GetFrameNodeName(frame):nullptr;
 if(!node)return -1;
 std::string name(node);
 for(char& c:name)if(c>='A'&&c<='Z')c+= 'a'-'A';
 if(name=="shead")return 0;
 if(name=="storso")return 1;
 if(name=="smid")return 2;
 if(name=="swaist")return 3;
 if(name.find("upperarm")!=std::string::npos)return 4;
 if(name.find("lowerarm")!=std::string::npos)return 5;
 if(name=="slhand"||name=="srhand")return 6;
 if(name.find("upperleg")!=std::string::npos)return 7;
 if(name.find("lowerleg")!=std::string::npos)return 8;
 if(name=="sfootl"||name=="sfootr")return 9;
 return -1;
}

bool ProjectShockUV(RpGeometry& geometry,int cell,std::vector<rw::TexCoords>& original){
 if(cell<0||geometry.numTexCoordSets==0||geometry.numVertices==0||!geometry.morphTargets)return false;
 auto* uv=geometry.texCoords[0];
 const auto* vertices=geometry.morphTargets[0].vertices;
 if(!uv||!vertices)return false;

 const auto across=[](const rw::V3d& vertex){return vertex.z;};
 const auto along=[cell](const rw::V3d& vertex){
  if(cell<4)return -vertex.x;
  return cell==9?-vertex.y:vertex.x;
 };
 float uMin=across(vertices[0]),uMax=uMin,vMin=along(vertices[0]),vMax=vMin;
 for(int i=1;i<geometry.numVertices;++i){
  const auto& v=vertices[i];
  uMin=std::min(uMin,across(v));uMax=std::max(uMax,across(v));
  vMin=std::min(vMin,along(v));vMax=std::max(vMax,along(v));
 }
 if(uMax-uMin<.001f||vMax-vMin<.001f)return false;

 original.assign(uv,uv+geometry.numVertices);
 geometry.lock(rw::Geometry::LOCKTEXCOORDS1);
 for(int i=0;i<geometry.numVertices;++i){
  const auto& v=vertices[i];
  uv[i].u=(128.f*(cell%4)+1.f+126.f*(across(v)-uMin)/(uMax-uMin))/512.f;
  uv[i].v=(128.f*(cell/4)+1.f+126.f*(along(v)-vMin)/(vMax-vMin))/512.f;
 }
 geometry.unlock();
 return true;
}
}
struct Re3IndustryShockShade::Data {
 struct Material {
  RpMaterial* handle;
  RwRGBA color;
  RwTexture* originalTexture;
  RwSurfaceProperties properties;
  bool substituted;
 };
 struct Geometry {
  RpGeometry* handle;
  RwUInt32 flags;
  std::vector<rw::TexCoords> uv;
 };
 std::vector<Geometry> geometries;
 std::vector<Material> materials;
 RwTexture* bones=nullptr;
 RwRGBAReal ambient{};
 bool changedAmbient=false;
};
Re3IndustryShockShade::Re3IndustryShockShade(CPed& ped){
 const auto age=ShockAge(ped,CTimer::GetTimeInMilliseconds());
 if(age>=Industrial().arcTime.shade||!ped.GetClump())return;
 data=new Data;
 if(arcDictionary&&(age/Industrial().arcTime.flicker)%2==0)
  data->bones=RwTexDictionaryFindNamedTexture(arcDictionary,ModData::AssetName("ShockBones"));
 RpClumpForAllAtomics(ped.GetClump(),[](RpAtomic* atomic,void* context){
  auto& shade=*static_cast<Data*>(context);
  auto* geometry=RpAtomicGetGeometry(atomic);
  if(!geometry||std::any_of(shade.geometries.begin(),shade.geometries.end(),[geometry](const auto& entry){return entry.handle==geometry;}))return atomic;
  const auto flags=RpGeometryGetFlags(geometry);
  shade.geometries.push_back({geometry,flags,{}});
  const bool projected=shade.bones&&ProjectShockUV(*geometry,ShockAtlasCell(atomic),shade.geometries.back().uv);
  RpGeometrySetFlags(geometry,flags|rpGEOMETRYMODULATEMATERIALCOLOR);
  struct Blend {Data& shade;bool projected;};
  Blend blend{shade,projected};
  RpGeometryForAllMaterials(geometry,[](RpMaterial* material,void* context){
   auto& blend=*static_cast<Blend*>(context);
   auto& list=blend.shade.materials;
   if(std::any_of(list.begin(),list.end(),[material](const auto& item){return item.handle==material;}))return material;
   const auto originalColor=*RpMaterialGetColor(material);
   auto* originalTexture=RpMaterialGetTexture(material);
   const bool useBones=blend.projected&&originalTexture;
   list.push_back({material,originalColor,originalTexture,material->surfaceProps,useBones});
   if(useBones){
    RwTextureAddRef(originalTexture);
    RpMaterialSetTexture(material,blend.shade.bones);
    auto luminous=list.back().properties;luminous.ambient=1.f;luminous.diffuse=0.f;
    material->surfaceProps=luminous;
   }
   const RwRGBA cleared=useBones?RwRGBA{255,255,255,originalColor.alpha}:RwRGBA{1,2,5,originalColor.alpha};
   RpMaterialSetColor(material,&cleared);
   return material;
  },&blend);
  return atomic;
 },data);
 if(pAmbient&&std::any_of(data->materials.begin(),data->materials.end(),[](const auto& item){return item.substituted;})){
  data->ambient=pAmbient->color;
  data->changedAmbient=true;
  const RwRGBAReal neutral{1.f,1.f,1.f,1.f};
  RpLightSetColor(pAmbient,&neutral);
 }
}
bool Re3IndustryShockShade::UsesNeutralAmbient() const { return data && data->changedAmbient; }
Re3IndustryShockShade::~Re3IndustryShockShade(){
 if(!data)return;
 if(data->changedAmbient)RpLightSetColor(pAmbient,&data->ambient);
 for(auto& material:data->materials){
  RpMaterialSetColor(material.handle,&material.color);
  if(material.substituted){
   RpMaterialSetTexture(material.handle,material.originalTexture);
   material.handle->surfaceProps=material.properties;
   RwTextureDestroy(material.originalTexture);
  }
 }
 for(auto& geometry:data->geometries){
  auto* handle=geometry.handle;
  RpGeometrySetFlags(handle,geometry.flags);
  if(geometry.uv.empty())continue;
  handle->lock(rw::Geometry::LOCKTEXCOORDS1);
  std::copy(geometry.uv.begin(),geometry.uv.end(),handle->texCoords[0]);
  handle->unlock();
 }
 delete data;
}
struct Re3IndustryPipeMotion::Data {
 RpGeometry* geometry;
 RwFrame* frame=nullptr;
 RwV3d previousPosition{};
 struct SavedVertex { int index; float x,z; };
 std::vector<SavedVertex> original;
};
bool Re3IndustryModelDeforms(int model)
{
 return movingPipeModels.count(model) || std::any_of(pipeMotion.begin(),pipeMotion.end(),
     [model](const PipeMotion& pipe){return pipe.model==model;});
}
Re3IndustryPipeMotion::Re3IndustryPipeMotion(CEntity& entity){
 if(!entity.IsBuilding()||CTimer::GetIsPaused()||(!pipeModelsRead&&pipeMotion.empty()))return;
 const auto* first=entity.m_rwObject;
 if(!first||RwObjectGetType(first)!=rpATOMIC)return;
 const int model=entity.GetModelIndex();
 const auto pos=entity.GetPosition();
 const float distance2=(pos-TheCamera.GetPosition()).MagnitudeSqr();
 const auto& motionPolicy=Industrial().pipe;
 if(distance2>motionPolicy.range*motionPolicy.range)return;
 auto* atomic=reinterpret_cast<RpAtomic*>(entity.m_rwObject);
 const double elapsed=double(CTimer::GetTimeInMilliseconds())*.001;
 if(movingPipeModels.count(model)){
  auto* frame=RpAtomicGetFrame(atomic);
  if(!frame)return;
  data=new Data{};
  data->frame=frame;
  auto* matrix=RwFrameGetMatrix(frame);
  data->previousPosition=matrix->pos;
  // Keep the displacement small at the stationary elbow seams. Model IDs
  // are stable for this export, so each straight run has its own vibration.
  const auto key=uint32_t(model);
  const double phase=2.0*PI*gta2k::PlumeVariation(key);
  const double rate=motionPolicy.frequency+motionPolicy.variation*gta2k::PlumeVariation(key*6271u);
  const double angle=2.0*PI*elapsed*rate+phase;
  matrix->pos.x+=float(motionPolicy.horizontal*std::sin(angle+motionPolicy.phase));
  matrix->pos.z+=float(motionPolicy.vertical*std::sin(angle)+motionPolicy.overtone*std::sin(angle*motionPolicy.harmonic));
  RwFrameUpdateObjects(frame);
  return;
 }
 if(distance2>motionPolicy.nearRange*motionPolicy.nearRange||pipeMotion.empty())return;
 auto* geometry=RpAtomicGetGeometry(atomic);
 if(!geometry||!geometry->morphTargets||!geometry->morphTargets[0].vertices)return;
 auto* vertices=geometry->morphTargets[0].vertices;
 for(const auto& pipe:pipeMotion){
  if(pipe.model!=model)continue;
  const float radius2=pipe.radius*pipe.radius;
  const float duration=float(CTimer::GetTimeInMilliseconds()%10000u)*.001f;
  const float motion=motionPolicy.bend*(motionPolicy.bass*std::sin(duration*motionPolicy.frequency*2.f*PI+pipe.from.y)+motionPolicy.treble*std::sin(duration*motionPolicy.second*2.f*PI));
  if(std::abs(motion)<motionPolicy.minimum)continue;
  for(int j=0;j<geometry->numVertices;++j){
   const auto& vertex=vertices[j];
   // Composed pp_rt chunks have identity rotation and baked world axes.
   const float height=vertex.z+pos.z;
   if(height<=pipe.from.z||height>pipe.to.z+.025f)continue;
   const float dx=vertex.x+pos.x-pipe.from.x,dy=vertex.y+pos.y-pipe.from.y;
   if(dx*dx+dy*dy>radius2)continue;
   if(!data){data=new Data{};data->geometry=geometry;geometry->lock(rw::Geometry::LOCKVERTICES);}
   data->original.push_back({j,vertex.x,vertex.z});
   const float flex=std::clamp((height-pipe.from.z)/(pipe.to.z-pipe.from.z),0.f,1.f);
   vertices[j].x+=motion*flex*flex;
  }
 }
 if(data)data->geometry->unlock();
}
Re3IndustryPipeMotion::~Re3IndustryPipeMotion(){
 if(!data)return;
 if(data->frame){
  RwFrameGetMatrix(data->frame)->pos=data->previousPosition;
  RwFrameUpdateObjects(data->frame);
  delete data;
  return;
 }
 auto* geometry=data->geometry;
 geometry->lock(rw::Geometry::LOCKVERTICES);
 auto* vertices=geometry->morphTargets[0].vertices;
 for(auto i=data->original.rbegin();i!=data->original.rend();++i){
  vertices[i->index].x=i->x;
  vertices[i->index].z=i->z;
 }
 geometry->unlock();
 delete data;
}
void Re3IndustryReset(){
#ifdef RW_D3D11
 RetireIndustryArcs();
#endif
 ReleaseWorkerModel();pipeMotion.clear();movingPipeModels.clear();pipeModelsRead=false;for(auto& pair:plumes)pair.first->m_nAlpha=0;plumes.clear();const auto*api=Service();for(uint32_t i=0;i<slots.size();++i){StopWarning(i);Re3IndustryActor a{};if(api&&api->actor(api->user,i,&a))Remove(slots[i],a.kind,true);slots[i]={};}last=0;
 if(arcDictionary)RwTexDictionaryDestroy(arcDictionary);arcDictionary=nullptr;arcTexture=featherTexture=nullptr;arcLoadRetry=0;shocks.clear();ResetSounds();
}
namespace {
struct ArcRenderStates {
 const RwRenderState states[10]={rwRENDERSTATEZWRITEENABLE,rwRENDERSTATEZTESTENABLE,rwRENDERSTATEVERTEXALPHAENABLE,
  rwRENDERSTATESRCBLEND,rwRENDERSTATEDESTBLEND,rwRENDERSTATETEXTURERASTER,rwRENDERSTATECULLMODE,
  rwRENDERSTATETEXTUREFILTER,rwRENDERSTATETEXTUREADDRESSU,rwRENDERSTATETEXTUREADDRESSV};
 uintptr_t saved[10]{};
 ArcRenderStates(){
  for(unsigned i=0;i<10;++i)RwRenderStateGet(states[i],&saved[i]);
  RwRenderStateSet(states[0],(void*)FALSE);
  RwRenderStateSet(states[1],(void*)TRUE);
  RwRenderStateSet(states[2],(void*)TRUE);
  RwRenderStateSet(states[3],(void*)rwBLENDSRCALPHA);
  RwRenderStateSet(states[4],(void*)rwBLENDONE);
  RwRenderStateSet(states[6],(void*)rwCULLMODECULLNONE);
  RwRenderStateSet(states[7],(void*)rwFILTERLINEAR);
  RwRenderStateSet(states[8],(void*)rwTEXTUREADDRESSCLAMP);
  RwRenderStateSet(states[9],(void*)rwTEXTUREADDRESSCLAMP);
 }
 ~ArcRenderStates(){
  for(unsigned i=0;i<10;++i)RwRenderStateSet(states[i],(void*)saved[i]);
 }
};
void Vertex(RwIm3DVertex& vertex,const CVector& point,float u,float v,RwRGBA color){
 RwIm3DVertexSetPos(&vertex,point.x,point.y,point.z);
 RwIm3DVertexSetU(&vertex,u);RwIm3DVertexSetV(&vertex,v);
 RwIm3DVertexSetRGBA(&vertex,color.red,color.green,color.blue,color.alpha);
}
void Quad(const CVector& a,const CVector& b,const CVector& c,const CVector& d,RwRGBA col,RwRaster* raster){
 RwIm3DVertex v[4];RwImVertexIndex indices[]{0,1,2,0,2,3};
 Vertex(v[0],a,0,1,col);Vertex(v[1],b,1,1,col);Vertex(v[2],c,1,0,col);Vertex(v[3],d,0,0,col);
 RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);
 if(RwIm3DTransform(v,4,nullptr,rwIM3D_VERTEXUV)){
  RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST,indices,6);RwIm3DEnd();
 }
}
void Ribbon(const std::array<Re3IndustryPoint,9>& points,float width,RwRGBA color,RwRaster* raster){
 RwIm3DVertex verts[32];RwImVertexIndex indices[48];int count=0,indexCount=0;
 for(size_t j=1;j<points.size();++j){
  const auto p=V(points[j-1]),q=V(points[j]);
  auto side=CrossProduct(q-p,TheCamera.GetPosition()-(p+q)*.5f);
  const float length=side.Magnitude();if(length<.0001f)continue;side*=width/length;
  for(int offset:{0,1,2,0,2,3})indices[indexCount++]=RwImVertexIndex(count+offset);
  Vertex(verts[count++],p-side,0,1,color);Vertex(verts[count++],p+side,1,1,color);
  Vertex(verts[count++],q+side,1,0,color);Vertex(verts[count++],q-side,0,0,color);
 }
 RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);
 if(count&&RwIm3DTransform(verts,count,nullptr,rwIM3D_VERTEXUV)){
  RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST,indices,indexCount);RwIm3DEnd();
 }
}

}
#ifdef RW_D3D11
#include "IndustryArcDraw.inc"

void Re3IndustryRenderArcs()
{
    if (CTimer::GetIsPaused() || CReplay::IsPlayingBack() || CCutsceneMgr::IsCutsceneProcessing()) return;
    if (auto view=std::atomic_load(&publishedArcs)) DrawIndustryArcs(*view);
}
#else
void Re3IndustryRenderArcs(){
 if(CTimer::GetIsPaused()||CReplay::IsPlayingBack()||CCutsceneMgr::IsCutsceneProcessing()||!FindPlayerPed())return;
 const auto*api=Service();int marker=-1;
 if(!api||!arcTexture||!CModelInfo::GetModelInfo(ModData::AssetName("PipeMarker"),&marker))return;
 const auto now=CTimer::GetTimeInMilliseconds();
 ArcRenderStates states;
 for(uint32_t i=0;i<api->count(api->user)&&i<slots.size();++i){
  Re3IndustryActor a{};if(!api->actor(api->user,i,&a)||a.kind!=RE3_INDUSTRY_ARC||a.count<2||!api->active(api->user,i,CClock::GetHours()))continue;
  const float distance=IndustryDistance(TheCamera.GetPosition(),V(a.points[0]));
  const float flash=gta2k::IndustryArcFlash(now,uint32_t(a.heading));
  if(!flash||distance>=Industrial().arcGeometry.range)continue;
  const float fade=std::clamp((Industrial().arcGeometry.range-distance)/Industrial().arcGeometry.fade,0.f,1.f)*flash;
  const auto endpoint=gta2k::IndustryArcEndpoint(now,uint32_t(a.heading),i,a.count);
  const bool strike=endpoint>=2;
  const auto end=a.points[endpoint];
  const auto points=gta2k::IndustryArcPoints(a.points[0],end,now,i);
  auto* feather=featherTexture?featherTexture->raster:nullptr;
  Ribbon(points,Industrial().arcGeometry.halo,ArcGlow(feather!=nullptr,fade),feather);
  if(distance<Industrial().arcBranch.range && strike && (gta2k::ArcHash(i)%3)!=0){
   auto branchEnd=V(end);
   branchEnd.x+=Industrial().arcBranch.x+float(gta2k::ArcHash(i)%27)*Industrial().arcBranch.step;
   branchEnd.y-=Industrial().arcBranch.y;
   branchEnd.z+=Industrial().arcBranch.z;
   const auto branch=gta2k::IndustryArcPoints(points[5],{branchEnd.x,branchEnd.y,branchEnd.z},now,i+103u);
   Ribbon(branch,Industrial().arcBranch.width,ArcTint(Industrial().arcFork,fade),nullptr);
  }
  Ribbon(points,Industrial().arcBranch.band,ArcTint(Industrial().arcBand,fade),nullptr);
  Ribbon(points,Industrial().arcGeometry.core,ArcTint(Industrial().arcCore,fade),nullptr);
  const auto at=V(end)+CVector(0,0,Industrial().arcBranch.lift);
  const auto right=TheCamera.GetRight()*(strike?Industrial().arcBranch.strikeSize:Industrial().arcBranch.sparkSize);
  const auto up=TheCamera.GetUp()*(strike?Industrial().arcBranch.strikeSize:Industrial().arcBranch.sparkSize);
  Quad(at-right-up,at+right-up,at+right+up,at-right+up,ArcTint(Industrial().arcEnd,fade),arcTexture->raster);
 }

}
#endif
namespace {
using ArcStaff = std::unordered_set<CPed*>;
void StrikeCars(const std::array<Re3IndustryPoint,9>& points,const CVector& midpoint,
                float reach,const ArcStaff& staff){
 auto* vehicles=CPools::GetVehiclePool();
 if(!vehicles)return;
 for(int j=0;j<vehicles->GetSize();++j){
  auto* car=vehicles->GetSlot(j);
  if(!car||!car->IsCar()||!car->bCanBeDamaged||car->bExplosionProof||
     car->GetStatus()==STATUS_WRECKED||IndustryDistance(car->GetPosition(),midpoint)>reach+car->GetBoundRadius())
   continue;
  auto* model=car->GetColModel();
  if(!model)continue;
  for(size_t k=1;k<points.size();++k){
   const auto from=V(points[k-1]),to=V(points[k]);CColPoint contact{};float fraction=1.f;
   if(!CCollision::ProcessLineOfSight(CColLine(from,to),car->GetMatrix(),*model,contact,fraction,false)||
      !CWorld::GetIsLineOfSightClear(from,contact.point,true,false,false,true,true,false))
    continue;
   // Native car blasts apply their gameplay damage synchronously. Protect
   // owned staff from this blast without changing their other damage rules.
   std::array<CPed*,RE3_INDUSTRY_MAX_RECORDS> protectedNow{};
   size_t count=0;
   for(auto* ped:staff)if(!ped->bExplosionProof){
    ped->bExplosionProof=true;protectedNow[count++]=ped;
   }
   car->BlowUpCar(nullptr);
   for(size_t index=0;index<count;++index)protectedNow[index]->bExplosionProof=false;
   break;
  }
 }
}
void StrikePedestrians(const std::array<Re3IndustryPoint,9>& points,const CVector& at,
                       float reach,bool strike,uint32_t now,const ArcStaff& staff){
 auto* pool=CPools::GetPedPool();
 if(!pool)return;
 shocks.resize(pool->GetSize());
 for(int i=0;i<pool->GetSize();++i){
  auto* ped=pool->GetSlot(i);
  if(!ped||ped->DyingOrDead()||ped->bInVehicle||staff.count(ped)||IndustryDistance(ped->GetPosition(),at)>reach)
   continue;
  const int ref=CPools::GetPedRef(ped);
  auto& shock=shocks[i];
  if(!gta2k::IndustryArcShockReady(now,shock.at,shock.ref==ref))continue;
  const auto pos=ped->GetPosition(),delta=pos-V(points.back());
  Re3IndustryPoint contact{};
  const bool insideStrike=strike&&delta.MagnitudeSqr2D()<Industrial().arcGeometry.strike*Industrial().arcGeometry.strike&&delta.z>-Industrial().arcHit.below&&delta.z<Industrial().arcHit.above;
  if(insideStrike){contact=points.back();contact.z+=Industrial().arcHit.lift;}
  else if(!gta2k::IndustryArcContact(points,{pos.x,pos.y,pos.z},contact))continue;
  if(!CWorld::GetIsLineOfSightClear(pos,V(contact),true,false,false,true,true,false))continue;
  // The native environmental hit respects armour and mission protections.
  const float before=ped->m_fHealth+ped->m_fArmour;
  ped->InflictDamage(nullptr,WEAPONTYPE_FALL,Industrial().arcHit.damage,PEDPIECE_TORSO,0);
  if(ped->m_fHealth+ped->m_fArmour<before||ped->DyingOrDead()){
   shock={ref,now};ped->Say(SOUND_PED_DAMAGE);
  }
 }
}
}
void Re3IndustryUpdate(){
#ifdef RW_D3D11
 std::shared_ptr<ArcView> arcs;
#endif
 if(CTimer::GetIsPaused()||CReplay::IsPlayingBack()||CCutsceneMgr::IsCutsceneProcessing()||!FindPlayerPed()){for(uint32_t i=0;i<warnings.size();++i)StopWarning(i);StopSounds();
#ifdef RW_D3D11
 RetireIndustryArcs();
#endif
 return;}
 const auto*api=Service();int marker=-1;if(!api||!CModelInfo::GetModelInfo(ModData::AssetName("PipeMarker"),&marker)){for(uint32_t i=0;i<warnings.size();++i)StopWarning(i);StopSounds();
#ifdef RW_D3D11
 RetireIndustryArcs();
#endif
 return;}
 LoadMovingPipeModels();
 const auto& cfg=Industrial();
 const auto now=CTimer::GetTimeInMilliseconds();const bool populationTick=!last||uint32_t(now-last)>=cfg.populationTime.tick;if(populationTick)last=now;
 const auto eye=FindPlayerCoors();bool created=false;
 if(populationTick)pipeMotion.clear();
 unsigned arcLights=0,arcSparks=0;
 bool staffCollected=false,workerNearby=false;ArcStaff staff;
 std::array<SoundAt,VoiceCount> mix;
 for(uint32_t i=0;i<api->count(api->user)&&i<slots.size();++i){
  Re3IndustryActor a{};if(!api->actor(api->user,i,&a)||!a.count||a.count>64)continue;auto&s=slots[i];const float distance=IndustryDistance(eye,V(a.points[0]));
  if(a.kind==RE3_INDUSTRY_ARC){
   if(a.count<2)continue;
   const float flash=gta2k::IndustryArcFlash(now,uint32_t(a.heading));
   const float cameraDistance=IndustryDistance(TheCamera.GetPosition(),V(a.points[0]));
   const auto endpoint=gta2k::IndustryArcEndpoint(now,uint32_t(a.heading),i,a.count);
   const bool strike=endpoint>=2;
   const auto end=a.points[endpoint];
   const auto soundAt=V(a.points[strike?endpoint:a.count>2?2:1]);
   mix[Electrical].Offer(soundAt,cfg.audioGain.arc+cfg.audioGain.flash*flash);
#ifdef RW_D3D11
   if(!flash || (!arcTexture && cameraDistance>=Industrial().arcGeometry.range) || !api->active(api->user,i,CClock::GetHours()))continue;
   if(cameraDistance<Industrial().arcGeometry.range)ArcTexture(now);
   if(arcTexture) {
    if(!arcs) {
     arcs=std::make_shared<ArcView>();
     arcs->spark=rw::d3d11::CaptureSpriteTexture(arcTexture->raster);
     arcs->feather=rw::d3d11::CaptureSpriteTexture(featherTexture ? featherTexture->raster : nullptr);
    }
    arcs->active.push_back({a.points[0],end,now,i,flash,strike});
   }
   if(cameraDistance<Industrial().arcGeometry.range&&arcTexture){
#else
   if(cameraDistance<Industrial().arcGeometry.range&&flash&&api->active(api->user,i,CClock::GetHours())&&ArcTexture(now)){
#endif
    const auto at=(V(a.points[0])+V(end))*.5f;
    if(cameraDistance<cfg.arcLight.distance&&arcLights++<cfg.arcBudget.lights)CPointLights::AddLight(CPointLights::LIGHT_POINT,strike?V(end):at,CVector(0,0,0),cfg.arcLight.radius,cfg.arcLight.red*flash,cfg.arcLight.green*flash,cfg.arcLight.blue*flash,CPointLights::FOG_NONE,false);
    // Damage only the same active jagged path that is drawn. No radius damage
    // across the yard, through walls, during the off phase, or if the raster failed.
    const float reach=(V(end)-V(a.points[0])).Magnitude()*.5f+Industrial().arcGeometry.strike+3.f;
    if(IndustryDistance(eye,at)<reach+cfg.arcHit.proximity){
     if(!staffCollected){
      for(const auto& slot:slots)if(slot.arcProtected)if(auto*ped=Ped(slot))staff.insert(ped);
      staffCollected=true;
     }
     const auto points=gta2k::IndustryArcPoints(a.points[0],end,now,i);
     StrikeCars(points,at,reach,staff);
     StrikePedestrians(points,at,reach,strike,now,staff);
    }
    if(cameraDistance<cfg.arcSpark.distance&&int32_t(now-s.wait)>=0&&arcSparks++<cfg.arcBudget.sparks){
     auto*p=CParticle::AddParticle(PARTICLE_SPARK_SMALL,V(end),CVector(cfg.arcSpark.dx,-cfg.arcSpark.dy,cfg.arcSpark.dz),nullptr,cfg.arcSpark.size,CRGBA(cfg.arcSparkColor.r,cfg.arcSparkColor.g,cfg.arcSparkColor.b,cfg.arcSparkColor.a),0,0,0,cfg.arcBudget.life,Industrial().arcGeometry.range);
     if(p)s.wait=now+cfg.arcBudget.delay;
    }
   }continue;
  }
  if(a.kind==RE3_INDUSTRY_WARNING){
   // A short localized operational warning, not a city-wide permanent alarm.
   const bool on=distance<cfg.beacon.alarmRange&&api->active(api->user,i,CClock::GetHours())&&now%cfg.beaconTime.alarmPeriod<cfg.beaconTime.alarmOn;
   auto&w=warnings[i];
   if(!on){StopWarning(i);continue;}
   if(!AEHANDLE_IS_OK(w.AudioEntity)){w.Posn=V(a.points[0]);w.AudioId=SCRIPT_SOUND_BANK_ALARM_LOOP_S;w.AudioEntity=DMAudio.CreateLoopingScriptObject(&w);}
   continue;
  }
  if(a.kind==RE3_INDUSTRY_BEACON){
   if(distance<cfg.beacon.distance&&api->active(api->user,i,CClock::GetHours())&&(now+uint32_t(a.heading))%cfg.beaconTime.period<cfg.beaconTime.on){
    const auto at=V(a.points[0]);auto towardCamera=TheCamera.GetPosition()-at;
    const float length=towardCamera.Magnitude();if(length>.01f)towardCamera*=cfg.beacon.offset/length;else towardCamera=CVector(0,0,cfg.beacon.offset);
    // The exported lens has collision. Place its billboard just outside that
    // shell so native line-of-sight testing does not occlude its own light.
    const auto glow=at+towardCamera;
    CCoronas::RegisterCorona(0x50500000u+i,cfg.beaconColor.r,cfg.beaconColor.g,cfg.beaconColor.b,cfg.beaconColor.a,glow,cfg.beacon.size,cfg.beacon.distance,CCoronas::TYPE_STAR,CCoronas::FLARE_NONE,CCoronas::REFLECTION_OFF,CCoronas::LOSCHECK_ON,CCoronas::STREAK_OFF,0.f);
    CPointLights::AddLight(CPointLights::LIGHT_POINT,glow,CVector(0,0,0),cfg.beacon.radius,cfg.beacon.red,cfg.beacon.green,cfg.beacon.blue,CPointLights::FOG_NONE,false);
   }continue;
  }
  if(a.kind==RE3_INDUSTRY_VIBRATING_PIPE){
   if(movingPipeModels.empty()&&populationTick&&a.count==2&&distance<cfg.pipe.activeRange){
    int model=-1;
    if(CModelInfo::GetModelInfo(a.model,&model))pipeMotion.push_back({model,a.points[0],a.points[1],a.heading});
   }
   continue;
  }
  if(a.kind>=RE3_INDUSTRY_PUMP){
   const auto at=V(a.points[0]);
   if(a.kind==RE3_INDUSTRY_PUMP){
    mix[Pump].Offer(at,cfg.audioGain.pump);
    continue;
   }
   const uint32_t clock=now+uint32_t(a.heading);
   const uint32_t cycle=clock/cfg.ventTime.period;
   const uint32_t begin=cfg.ventTime.offset+gta2k::ArcHash(cycle*137u+i)%cfg.ventTime.jitter;
   const bool relief=a.kind==RE3_INDUSTRY_RELIEF;
   if(relief&&(clock%cfg.ventTime.period<begin||clock%cfg.ventTime.period>=begin+cfg.ventTime.release))continue;
   mix[relief?Relief:Vent].Offer(at,relief?cfg.audioGain.relief:cfg.audioGain.vent);
   if(distance<cfg.vent.range&&int32_t(now-s.wait)>=0&&plumes.size()<cfg.plumeBudget.limit){
    const float phase=float((now/90+i*71)%360)*.0174533f;
    auto* p=CParticle::AddParticle(PARTICLE_CARCOLLISION_DUST,at,CVector(0,0,0),nullptr,cfg.vent.initial,
         CRGBA(cfg.ventColor.r,cfg.ventColor.g,cfg.ventColor.b,cfg.ventColor.a),0,0,0,cfg.ventTime.life,cfg.vent.draw);
    if(p)plumes[p]={at,now,phase,false,a.kind};
    s.wait=now+(relief?cfg.ventTime.reliefDelay:cfg.ventTime.ventDelay+gta2k::ArcHash(now+i)%cfg.ventTime.ventJitter);
   }
   continue;
  }
  if(a.kind>=RE3_INDUSTRY_STEAM){
   // Keep the native pool and alpha blend, but render these owned particles
   // with cloudmasked instead of the directional car-collision sprite.
   // Per-call range overrides the donor's 400 m gate without changing cars.
   if((TheCamera.GetPosition()-V(a.points[0])).MagnitudeSqr()<cfg.plume.range*cfg.plume.range&&int32_t(now-s.wait)>=0){
    const bool tower=a.kind==RE3_INDUSTRY_STEAM;
    const float phase=2.f*PI*gta2k::PlumeVariation(now+i*1109u);
    bool emitted=false;
    for(int puff=0;puff<(tower?int(cfg.plumeBudget.towerPuffs):1)&&plumes.size()<cfg.plumeBudget.limit;++puff){
     const float angle=phase+puff*(2.f*PI/float(cfg.plumeBudget.towerPuffs));
     const float radius=tower?std::clamp(a.heading,0.f,cfg.plumeSource.radius)*(cfg.plumeSource.inner+cfg.plumeSource.spread*float((now/250+puff*7)%13)/12.f):cfg.plumeSource.stackRadius;
     auto at=V(a.points[0])+CVector(std::cos(angle)*radius,std::sin(angle)*radius,cfg.plumeSource.lift);
     const auto profile=gta2k::IndustryPlumeProfile(tower,i,now+unsigned(puff)*3011u);
     // Only owned plumes bypass tyre-smoke friction. Native allocation,
     // raster, alpha blending and removal remain shared with the game.
     auto* particle=CParticle::AddParticle(PARTICLE_BURNINGRUBBER_SMOKE,at,CVector(0,0,0),nullptr,tower?cfg.tower.initial:cfg.stack.initial,tower?CRGBA(cfg.towerColor.r,cfg.towerColor.g,cfg.towerColor.b,cfg.towerColor.a):CRGBA(cfg.stackColor.r,cfg.stackColor.g,cfg.stackColor.b,cfg.stackColor.a),0,int((now/20+i*31)%360),0,int((profile.life+.1f)*1000.f),cfg.plume.range);
     if(particle){particle->m_nAlpha=0;particle->m_fExpansionRate=0;plumes[particle]={at,now,angle,tower,0,profile};emitted=true;}
    }
    // The engine's FPS-independent effects gate can reject this render frame.
    // Retry next frame; do not consume the emission deadline on rejection.
    if(emitted)s.wait=now+gta2k::IndustryPlumeDelay(tower,i,now);
   }continue;
  }
  if(!populationTick)continue;
  // End the previous shift once the player is far enough to avoid a nearby
  // disappearing worker. The next shift owns distinct, validated slots.
  if(s.attempted&&a.kind<RE3_INDUSTRY_PARKED&&!api->active(api->user,i,CClock::GetHours())&&distance>cfg.population.shift){Remove(s,a.kind,false);continue;}
  if(distance>cfg.population.retire){Remove(s,a.kind,false);continue;}
  // Request before the spawn window, and recover slots culled by the native
  // population system. A teleport into the yard must not suppress nearby staff
  // forever merely because the player never crossed the old 45 m boundary.
  if(!s.released&&distance<cfg.population.request){
   const int model=Model(a.model,a.kind>=RE3_INDUSTRY_PARKED);
   if(a.kind==RE3_INDUSTRY_WORKER&&model>=0&&std::string_view(a.model)==ModData::AssetName("IndustryWorker")){
    workerNearby=true;
    if(retainedWorkerModel!=model){
     ReleaseWorkerModel();
     CStreaming::RequestModel(model,STREAMFLAGS_DONT_REMOVE);
     retainedWorkerModel=model;
    }
   }else{
    Ready(model);
   }
  }
  if(s.attempted&&!s.released&&!(a.kind<RE3_INDUSTRY_PARKED?bool(Ped(s)):bool(Car(s)))){s={};s.wait=now+cfg.populationTime.retry;}
  if(!s.attempted&&!s.released&&!created&&distance>cfg.population.nearSpawn&&distance<cfg.population.farSpawn&&int32_t(now-s.wait)>=0){
   if(api->active(api->user,i,CClock::GetHours())){created=Spawn(s,a);Status(i,a,spawnReason,now);}
   else Status(i,a,"outside work shift",now);
  }
  // Parked cars have no route, but acquiring one must transfer ownership too.
  if(s.attempted&&a.kind>=RE3_INDUSTRY_PARKED){auto*c=Car(s);if(c&&(c==FindPlayerVehicle()||c->GetStatus()==STATUS_PLAYER||c->bHasBeenOwnedByPlayer))s.released=true;}
  if(s.attempted)Route(s,a,now);
 }
#ifdef RW_D3D11
 std::atomic_store(&publishedArcs,std::shared_ptr<const ArcView>(std::move(arcs)));
#endif
 if(populationTick&&!workerNearby)ReleaseWorkerModel();
 for(unsigned i=0;i<mix.size();++i)PlayLocalSound(static_cast<IndustryVoice>(i),mix[i]);
}
