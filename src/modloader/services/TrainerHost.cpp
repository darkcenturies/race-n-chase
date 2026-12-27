#define WITHWINDOWS
#define NOMINMAX
#include "common.h"
#include "Pickups.h"
#include "TrainerHost.h"
#include "TrainerCanvasHost.h"
#ifdef VICE_CITY_TRAINER
#ifndef COLLECTION_EXTERNAL_TRAINER
#include "../val/TrainerModule.h"
#endif
#include "VcTrainerNative.h"
#else
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "TutorialHost.h"
#include "DarkelMissionHost.h"
#include "DarkelWeaponHost.h"
#include "MissionFlowHost.h"
#include "BuskerHost.h"
#endif
#include "debugmenu.h"
#include "skeleton.h"
#include "platform.h"
#include "main.h"
#include "PlayerPed.h"
#include "PlayerInfo.h"
#include "Wanted.h"
#include "Pad.h"
#include "World.h"
#include "CutsceneMgr.h"
#include "Replay.h"
#include "Streaming.h"
#include "Collision.h"
#include "ColPoint.h"
#include "Game.h"
#include "Zones.h"
#include "WaterLevel.h"
#include "Vehicle.h"
#include "CarGen.h"
#include "WeaponInfo.h"
#if !defined(VICE_CITY_TRAINER) || !defined(COLLECTION_EXTERNAL_TRAINER)
#include "PhotoMode.h"
#endif
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#ifndef VICE_CITY_TRAINER
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
bool Gta2kWorldPickupLocation(int,CVector&);
#endif
#ifdef COLLECTION_EXTERNAL_TRAINER
#include "CollectionTrainer.inc"
#endif
namespace {
#ifdef COLLECTION_EXTERNAL_TRAINER
// The two collection hosts obtain their service from the optional shared package.
#elif defined(VICE_CITY_TRAINER)
const Re3TrainerService* Service(){return CampaignTrainerApi();}
#else
const Re3TrainerService* Service(){const auto* h=Re3GetModApi(1);if(!h||!h->service)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(h->service("gta2k-campaign",1));if(!c||c->size<RE3_CAMPAIGN_BYTES_THROUGH(trainer)||!c->trainer)return nullptr;const auto* a=c->trainer;return a->size>=sizeof(*a)&&a->version==1?a:nullptr;}
#endif
struct Entry {Re3TrainerEntry value{};void* address=nullptr;TriggerFunc trigger=nullptr;const char** strings=nullptr;};
std::vector<std::unique_ptr<Entry>> entries;uint64_t nextToken=0;HWND window=nullptr;WNDPROC previous=nullptr;
unsigned ValueSize(unsigned type){constexpr unsigned sizes[]={1,1,2,2,4,4,8,8,4,8};return type<std::size(sizes)?sizes[type]:0;}
Entry* Find(uint64_t token){for(auto& e:entries)if(e->value.token==token)return e.get();return nullptr;}
Entry* Find(MenuEntry* token){for(auto& e:entries)if(reinterpret_cast<MenuEntry*>(e.get())==token)return e.get();return nullptr;}
MenuEntry* Record(const char* group,const char* name,void* address,TriggerFunc trigger,unsigned type,double step,double minimum,double maximum,const char** strings=nullptr){auto owner=std::make_unique<Entry>();auto& e=*owner;e.value.size=sizeof(e.value);e.value.type=type;e.value.token=++nextToken;e.value.revision=1;e.value.step=step;e.value.minimum=minimum;e.value.maximum=maximum;strncpy(e.value.group,group?group:"Game",sizeof(e.value.group)-1);strncpy(e.value.name,name?name:"Action",sizeof(e.value.name)-1);e.address=address;e.trigger=trigger;e.strings=strings;auto* token=reinterpret_cast<MenuEntry*>(owner.get());entries.push_back(std::move(owner));return token;}
uint32_t ReadEntry(void*,uint32_t index,Re3TrainerEntry* out){if(!out||out->size<sizeof(*out)||index>=entries.size())return 0;const auto& e=*entries[index];*out=e.value;out->has_value=e.address!=nullptr;out->has_action=e.trigger!=nullptr;const auto count=e.value.maximum-e.value.minimum+1;out->choices=e.strings&&count>0&&count<=512&&std::floor(count)==count?uint32_t(count):0;if(e.address)memcpy(out->value,e.address,ValueSize(e.value.type));return 1;}
uint32_t Text(void*,uint64_t token,uint32_t index,char* out,uint32_t capacity){auto* e=Find(token);if(!e||!out||!capacity||capacity>4096||!e->strings||index>=512||index>e->value.maximum-e->value.minimum)return 0;const auto* s=e->strings[index];if(!s)s="";strncpy(out,s,capacity-1);out[capacity-1]=0;return 1;}
template<class T>bool Bound(const uint8_t* bytes,const Entry& e){T value{};memcpy(&value,bytes,sizeof(value));const auto n=double(value);return std::isfinite(n)&&n>=e.value.minimum&&n<=e.value.maximum;}
uint32_t Write(void*,uint64_t token,uint32_t revision,const uint8_t* bytes,uint32_t size){auto* e=Find(token);if(!e||e->value.revision!=revision||!e->address||!bytes||size!=ValueSize(e->value.type))return 0;bool valid=false;switch(e->value.type){case 0:valid=Bound<int8_t>(bytes,*e);break;case 1:valid=Bound<uint8_t>(bytes,*e);break;case 2:valid=Bound<int16_t>(bytes,*e);break;case 3:valid=Bound<uint16_t>(bytes,*e);break;case 4:valid=Bound<int32_t>(bytes,*e);break;case 5:valid=Bound<uint32_t>(bytes,*e);break;case 6:valid=Bound<int64_t>(bytes,*e);break;case 7:valid=Bound<uint64_t>(bytes,*e);break;case 8:valid=Bound<float>(bytes,*e);break;case 9:valid=Bound<double>(bytes,*e);break;}if(!valid)return 0;memcpy(e->address,bytes,size);if(e->trigger)e->trigger();return 1;}
void Fire(void*,uint64_t token,uint32_t revision){auto* e=Find(token);if(e&&e->value.revision==revision&&e->trigger)e->trigger();}
#ifdef VICE_CITY_TRAINER
using namespace vc_trainer;
#else
using V=Re3CharacterVector;CVector Native(V p){return {p.x,p.y,p.z};}V Copy(CVector p){return {p.x,p.y,p.z};}bool Finite(V p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
bool Controllable(CPlayerPed* p){return p&&!p->DyingOrDead()&&!CCutsceneMgr::IsCutsceneProcessing()&&!CReplay::IsPlayingBack()&&!CPad::GetPad(0)->DisablePlayerControls;}
uint32_t Player(void*,Re3TrainerPlayer* f){if(!f||f->size<sizeof(*f))return 0;*f={};f->size=sizeof(*f);f->story_wanted=CWanted::MaximumWantedLevel;if(CPhotoMode::IsPhotoModeEnabled())f->flags|=RE3_TRAINER_PHOTO;auto* p=FindPlayerPed();if(!p)return 1;f->flags|=RE3_TRAINER_PLAYER;if(Controllable(p))f->flags|=RE3_TRAINER_CONTROL;if(CPlayerPed::bNoWantedCheat)f->flags|=RE3_TRAINER_NO_WANTED;if(CPlayerPed::bInvincibleCheat)f->flags|=RE3_TRAINER_INVINCIBLE;if(CWorld::Players[CWorld::PlayerInFocus].m_bGetOutOfHospitalFree)f->flags|=RE3_TRAINER_HOSPITAL;if(p->m_pWanted){f->wanted_identity=uint64_t(reinterpret_cast<uintptr_t>(p->m_pWanted));f->wanted=p->m_pWanted->GetWantedLevel();}f->health=p->m_fHealth;f->armour=p->m_fArmour;CPhysical* entity=p;if(auto* car=FindPlayerVehicle()){entity=car;f->flags|=RE3_TRAINER_VEHICLE;if(car->IsCar())f->flags|=RE3_TRAINER_CAR;}f->position=Copy(entity->GetPosition());f->foot_offset=entity->GetDistanceFromCentreOfMassToBaseOfModel();return 1;}
uint32_t Action(void*,const Re3TrainerActionData* a){if(!a||a->size<sizeof(*a))return 0;if(a->operation==RE3_TRAINER_PHOTO_MODE){if(!a->a){CPhotoMode::DisablePhotoMode();return 1;}if(Controllable(FindPlayerPed())){CPhotoMode::EnablePhotoMode();return 1;}return 0;}auto* p=FindPlayerPed();if(!Controllable(p))return 0;
 switch(a->operation){case RE3_TRAINER_HEALTH:if(!std::isfinite(a->scalar)||a->scalar<0||a->scalar>100000)return 0;p->m_fHealth=a->scalar;return 1;case RE3_TRAINER_ARMOUR:if(!std::isfinite(a->scalar)||a->scalar<0||a->scalar>100000)return 0;p->m_fArmour=a->scalar;return 1;
 case RE3_TRAINER_WANTED:{if(!p->m_pWanted||a->a<0||a->a>6||a->b<0||a->b>6)return 0;const int story=CWanted::MaximumWantedLevel,chaos=CWanted::nMaximumWantedLevel;if(a->a>0)CPlayerPed::bNoWantedCheat=false;CWanted::SetMaximumWantedLevel(a->b);p->SetWantedLevel(a->a);CWanted::MaximumWantedLevel=story;CWanted::nMaximumWantedLevel=chaos;return 1;}
 case RE3_TRAINER_HOSPITAL_BONUS:CWorld::Players[CWorld::PlayerInFocus].m_bGetOutOfHospitalFree=true;return 1;
 case RE3_TRAINER_WEAPON:{if(a->a<WEAPONTYPE_BASEBALLBAT||a->a>=WEAPONTYPE_TOTAL_INVENTORY_WEAPONS||a->b<1||a->b>99999)return 0;const auto type=eWeaponType(a->a);const auto* info=CWeaponInfo::GetWeaponInfo(type);if(info->m_nModelId<0 || !CPickups::ModelForWeapon(type))return 0;CStreaming::RequestModel(info->m_nModelId,0);CStreaming::LoadAllRequestedModels(false);if(!CStreaming::HasModelLoaded(info->m_nModelId))return 0;p->GiveWeapon(type,uint32(a->b));if(a->c&&!p->bInVehicle)p->SetCurrentWeapon(type);if(info->m_nModelId>=0)CStreaming::SetModelIsDeletable(info->m_nModelId);return 1;}
 case RE3_TRAINER_CLEAR_WEAPONS:p->ClearWeapons();return 1;
 case RE3_TRAINER_TELEPORT:{if(!Finite(a->position))return 0;CPhysical* entity=p;if(auto* car=FindPlayerVehicle()){if(!car->IsCar())return 0;entity=car;}entity->Teleport(Native(a->position));entity->m_vecMoveSpeed=entity->m_vecTurnSpeed=CVector(0,0,0);CTheCarGenerators::GenerateEvenIfPlayerIsCloseCounter=20;return 1;}
 case RE3_TRAINER_HEADING:if(!std::isfinite(a->scalar))return 0;p->m_fRotationCur=p->m_fRotationDest=a->scalar;p->SetHeading(a->scalar);return 1;default:return 0;}}
uint32_t Owned(void*,int32_t type){auto* p=FindPlayerPed();return p&&type>=WEAPONTYPE_UNARMED&&type<WEAPONTYPE_TOTAL_INVENTORY_WEAPONS&&p->HasWeapon(uint8(type));}
int32_t SceneLoad(void*,const V* p,int32_t level){const auto previous=CGame::currLevel;if(!p||!Finite(*p))return previous;auto at=Native(*p);CGame::currLevel=level>=LEVEL_GENERIC&&level<=LEVEL_SUBURBAN?eLevelName(level):CTheZones::GetLevelFromPosition(&at);CCollision::SortOutCollisionAfterLoad();CStreaming::LoadScene(at);return previous;}
uint32_t Surface(void*,const V* p,float up,float down,Re3TrainerSurface* out){if(!out||!p||!Finite(*p)||!std::isfinite(up)||!std::isfinite(down)||up<0||down<0||up>10000||down>10000)return 0;*out={};CColPoint ground{};CEntity* hit=nullptr;const CVector top(p->x,p->y,p->z+up);out->found=CWorld::ProcessVerticalLine(top,p->z-down,ground,hit,true,false,false,true,false,false,nullptr);if(out->found){out->z=ground.point.z;out->normal_z=ground.normal.z;out->water=CWaterLevel::GetWaterLevel(p->x,p->y,ground.point.z,&out->water_z,true);}return 1;}
uint32_t Location(void*,int32_t index,V* out){if(!out)return 0;CVector p;const bool ok=index==4?Re3BuskerLocation(p):index==5?Re3BuskerArrival(p):Gta2kWorldPickupLocation(index,p);if(ok)*out=Copy(p);return ok;}
#endif
Re3TrainerHost Host(){return {sizeof(Re3TrainerHost),nullptr,Re3TrainerTexture,Re3TrainerTextureRelease,Re3TrainerIcon,Re3TrainerTriangles,ReadEntry,Text,Write,Fire,Player,Action,Owned,SceneLoad,Surface,Location,
#ifndef VICE_CITY_TRAINER
        Re3MissionFlowNative(),Re3DarkelMissionNative(),Re3DarkelWeaponNative(),Re3TutorialNative()
#else
        nullptr,nullptr,nullptr,nullptr
#endif
    };}
unsigned Modifiers(){return (GetKeyState(VK_CONTROL)<0?1u:0u)|(GetKeyState(VK_SHIFT)<0?2u:0u)|(GetKeyState(VK_MENU)<0?4u:0u);}
LRESULT CALLBACK Procedure(HWND hwnd,UINT message,WPARAM w,LPARAM l){const auto* a=Service();if(a){Re3TrainerEvent e{};e.size=sizeof(e);e.modifiers=Modifiers();e.focused=GetForegroundWindow()==hwnd;bool event=true;if(message==WM_KEYDOWN||message==WM_KEYUP||message==WM_SYSKEYDOWN||message==WM_SYSKEYUP){e.kind=RE3_TRAINER_KEY;e.key=uint32_t(w);e.down=message==WM_KEYDOWN||message==WM_SYSKEYDOWN;e.repeat=(l&(1LL<<30))!=0;}else if(message==WM_CHAR){e.kind=RE3_TRAINER_TEXT;e.key=uint32_t(w);}else if(message==WM_MOUSEWHEEL||message==WM_MOUSEHWHEEL){e.kind=RE3_TRAINER_WHEEL;const float delta=float(short(HIWORD(w)))/WHEEL_DELTA;if(message==WM_MOUSEWHEEL)e.wheel_y=delta;else e.wheel_x=delta;}else if(message==WM_KILLFOCUS||message==WM_SETFOCUS){e.kind=RE3_TRAINER_FOCUS;e.focused=message==WM_SETFOCUS;}else event=false;const bool wasOpen=a->opened(a->user)!=0;const bool consumed=event&&a->event(a->user,&e);if(wasOpen!=(a->opened(a->user)!=0)){ClipCursor(nullptr);if(GetCapture()==hwnd)ReleaseCapture();}if(consumed)return 0;}return previous?CallWindowProcW(previous,hwnd,message,w,l):DefWindowProcW(hwnd,message,w,l);}
void Input(){const auto hwnd=GetActiveWindow();if(!hwnd)return;if(window==hwnd&&previous)return;if(window&&previous&&IsWindow(window)&&reinterpret_cast<WNDPROC>(GetWindowLongPtrW(window,GWLP_WNDPROC))==Procedure)SetWindowLongPtrW(window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(previous));window=nullptr;previous=nullptr;if(hwnd&&IsWindow(hwnd)){SetLastError(0);const auto saved=SetWindowLongPtrW(hwnd,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(Procedure));if(saved||GetLastError()==0){window=hwnd;previous=reinterpret_cast<WNDPROC>(saved);}}}
struct RenderStates {RwRenderState states[10]{rwRENDERSTATEZTESTENABLE,rwRENDERSTATEZWRITEENABLE,rwRENDERSTATEVERTEXALPHAENABLE,rwRENDERSTATESRCBLEND,rwRENDERSTATEDESTBLEND,rwRENDERSTATESHADEMODE,rwRENDERSTATECULLMODE,rwRENDERSTATETEXTUREFILTER,rwRENDERSTATETEXTUREADDRESS,rwRENDERSTATETEXTURERASTER};void* values[10]{};RenderStates(){for(unsigned i=0;i<10;++i)RwRenderStateGet(states[i],&values[i]);RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)TRUE);RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)rwBLENDSRCALPHA);RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)rwBLENDINVSRCALPHA);RwRenderStateSet(rwRENDERSTATESHADEMODE,(void*)rwSHADEMODEGOURAUD);RwRenderStateSet(rwRENDERSTATECULLMODE,(void*)rwCULLMODECULLNONE);RwRenderStateSet(rwRENDERSTATETEXTUREFILTER,(void*)rwFILTERLINEAR);RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS,(void*)rwTEXTUREADDRESSCLAMP);}~RenderStates(){for(unsigned i=0;i<10;++i)RwRenderStateSet(states[i],values[i]);}};
}
bool Re3TrainerIsOpen(){const auto* a=Service();return a&&a->opened(a->user)!=0;}
void Re3TrainerClose(){if(const auto* a=Service())a->close(a->user);if(window&&GetCapture()==window)ReleaseCapture();ClipCursor(nullptr);}
void Re3TrainerShow(int page){if(const auto* a=Service())a->show(a->user,page);if(Re3TrainerIsOpen()){ClipCursor(nullptr);ReleaseCapture();}}
int Re3TrainerWantedCap(const CWanted* target,int cap){const auto* a=Service();if(!a||!target)return cap;auto* p=FindPlayerPed();return a->wanted_cap(a->user,uint64_t(reinterpret_cast<uintptr_t>(target)),cap,target->m_nWantedLevel,p&&p->m_pWanted==target&&!p->DyingOrDead());}
void Re3TrainerShutdown(){
#ifdef COLLECTION_EXTERNAL_TRAINER
    const auto* a = trainerService;
#else
    const auto* a = Service();
#endif
    if(a){const auto h=Host();a->release(a->user,&h);}
    Re3TrainerCanvasRelease();if(window&&previous&&IsWindow(window)&&reinterpret_cast<WNDPROC>(GetWindowLongPtrW(window,GWLP_WNDPROC))==Procedure)SetWindowLongPtrW(window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(previous));window=nullptr;previous=nullptr;}
void DebugMenuInit(){Re3TrainerShutdown();entries.clear();
#if defined(VICE_CITY_TRAINER) && !defined(COLLECTION_EXTERNAL_TRAINER)
    CampaignTrainerStart(std::filesystem::current_path());
#endif
}
void DebugMenuShutdown(){Re3TrainerShutdown();entries.clear();}
void DebugMenuProcess(){if(const auto* a=Service()){Input();const auto h=Host();a->process(a->user,&h);}}
static void GetTrainerClientPosition(HWND window, POINT& point){
    if(!window || !ScreenToClient(window,&point))return;
#ifdef RW_D3D11
    RECT client{};
    if(GetClientRect(window,&client) && client.right>0 && client.bottom>0){
        point.x=MulDiv(point.x,RsGlobal.width,client.right);
        point.y=MulDiv(point.y,RsGlobal.height,client.bottom);
    }
#endif
}
void DebugMenuRender(){const auto* a=Service();if(!a)return;Input();if(!a->opened(a->user)||!Scene.camera)return;static auto last=std::chrono::steady_clock::now();const auto now=std::chrono::steady_clock::now();Re3TrainerFrame f{};f.size=sizeof(f);f.delta=std::chrono::duration<float>(now-last).count();last=now;f.width=float(RsGlobal.width);f.height=float(RsGlobal.height);f.focused=window&&GetForegroundWindow()==window;f.modifiers=Modifiers();POINT p{};GetCursorPos(&p);GetTrainerClientPosition(window,p);f.mouse_x=float(p.x);f.mouse_y=float(p.y);const int buttons[]={VK_LBUTTON,VK_RBUTTON,VK_MBUTTON,VK_XBUTTON1,VK_XBUTTON2};for(unsigned i=0;i<5;++i)if(GetKeyState(buttons[i])<0)f.mouse_buttons|=1<<i;for(unsigned i=0;i<256;++i)f.keys[i]=GetKeyState(i)<0;const auto h=Host();RenderStates states;a->render(a->user,&h,&f);}
MenuEntry* DebugMenuAddInt8(const char* group,const char* name,int8* address,TriggerFunc trigger,int8 step,int8 minimum,int8 maximum,const char** strings){return Record(group,name,address,trigger,RE3_TRAINER_S8,double(step),double(minimum),double(maximum),strings);}
MenuEntry* DebugMenuAddUInt8(const char* group,const char* name,uint8* address,TriggerFunc trigger,uint8 step,uint8 minimum,uint8 maximum,const char** strings){return Record(group,name,address,trigger,RE3_TRAINER_U8,double(step),double(minimum),double(maximum),strings);}
MenuEntry* DebugMenuAddInt16(const char* group,const char* name,int16* address,TriggerFunc trigger,int16 step,int16 minimum,int16 maximum,const char** strings){return Record(group,name,address,trigger,RE3_TRAINER_S16,double(step),double(minimum),double(maximum),strings);}
MenuEntry* DebugMenuAddUInt16(const char* group,const char* name,uint16* address,TriggerFunc trigger,uint16 step,uint16 minimum,uint16 maximum,const char** strings){return Record(group,name,address,trigger,RE3_TRAINER_U16,double(step),double(minimum),double(maximum),strings);}
MenuEntry* DebugMenuAddInt32(const char* group,const char* name,int32* address,TriggerFunc trigger,int32 step,int32 minimum,int32 maximum,const char** strings){return Record(group,name,address,trigger,RE3_TRAINER_S32,double(step),double(minimum),double(maximum),strings);}
MenuEntry* DebugMenuAddUInt32(const char* group,const char* name,uint32* address,TriggerFunc trigger,uint32 step,uint32 minimum,uint32 maximum,const char** strings){return Record(group,name,address,trigger,RE3_TRAINER_U32,double(step),double(minimum),double(maximum),strings);}
MenuEntry* DebugMenuAddInt64(const char* group,const char* name,int64* address,TriggerFunc trigger,int64 step,int64 minimum,int64 maximum,const char** strings){return Record(group,name,address,trigger,RE3_TRAINER_S64,double(step),double(minimum),double(maximum),strings);}
MenuEntry* DebugMenuAddUInt64(const char* group,const char* name,uint64* address,TriggerFunc trigger,uint64 step,uint64 minimum,uint64 maximum,const char** strings){return Record(group,name,address,trigger,RE3_TRAINER_U64,double(step),double(minimum),double(maximum),strings);}
MenuEntry* DebugMenuAddFloat32(const char* group,const char* name,float* address,TriggerFunc trigger,float step,float minimum,float maximum){return Record(group,name,address,trigger,RE3_TRAINER_FLOAT,double(step),double(minimum),double(maximum));}
MenuEntry* DebugMenuAddFloat64(const char* group,const char* name,double* address,TriggerFunc trigger,double step,double minimum,double maximum){return Record(group,name,address,trigger,RE3_TRAINER_DOUBLE,double(step),double(minimum),double(maximum));}
MenuEntry* DebugMenuAddCmd(const char* group,const char* name,TriggerFunc trigger){return Record(group,name,nullptr,trigger,RE3_TRAINER_COMMAND,0,0,0);}
void DebugMenuEntrySetWrap(MenuEntry* token,bool wrap){if(auto* e=Find(token)){e->value.wrap=wrap;++e->value.revision;}}
void DebugMenuEntrySetAddress(MenuEntry* token,void* address){if(auto* e=Find(token)){e->address=address;++e->value.revision;}}
void DebugMenuEntrySetStrings(MenuEntry* token,const char** strings){if(auto* e=Find(token)){e->strings=strings;++e->value.revision;}}
