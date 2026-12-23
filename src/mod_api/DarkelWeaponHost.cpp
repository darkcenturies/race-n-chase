#include "common.h"
#include "DarkelHost.h"
#include "DarkelWeaponHost.h"
#include "DarkelRewardModelHost.h"
#include "PlayerPed.h"
#include "Weapon.h"
#include "WeaponInfo.h"
#include "Pad.h"
#include "Camera.h"
#include "Darkel.h"
#include "Pickups.h"
#include "World.h"
#include "Streaming.h"
#include "ModelIndices.h"
#include "Timer.h"
#include "CutsceneMgr.h"
#include "Sprite2d.h"
#include "TxdStore.h"
#include "Object.h"
#include "DMAudio.h"
#include "AudioScriptObject.h"
#include "MenuService.h"
#include "MenuHost.h"
#include <algorithm>
#include <array>
#include <vector>
const Re3DarkelWeaponService* Re3DarkelWeapons(){const auto*d=Re3CampaignDarkel();if(!d || !d->weapons)return nullptr;const auto*s=d->weapons;return s->size>=sizeof(*s) && s->version==1?s:nullptr;}
namespace {
CWeapon weapons[2];
int Base(uint32_t kind){return kind==RE3_DW_JAR?WEAPONTYPE_MOLOTOV:WEAPONTYPE_ROCKETLAUNCHER;}
bool Kind(uint32_t kind){return kind==RE3_DW_JAR || kind==RE3_DW_LAUNCHER;}
bool Owned(CPlayerPed*p,int base){return p->HasWeapon(base) && (base==WEAPONTYPE_UNARMED || p->GetWeapon(base).HasWeaponAmmoToBeUsed());}
uint32_t Frame(void*,Re3DarkelWeaponFrame*out){if(!out || out->size<sizeof(*out))return 0;auto*p=FindPlayerPed();if(!p)return 0;*out={};out->size=sizeof(*out);out->now=CTimer::GetTimeInMilliseconds();out->player=Re3DarkelPedToken(p);const auto at=p->GetPosition();out->position={at.x,at.y,at.z};out->current=p->m_currentWeapon;out->pending=p->m_nSelectedWepSlot;out->jar_base=WEAPONTYPE_MOLOTOV;out->launcher_base=WEAPONTYPE_ROCKETLAUNCHER;
 // The disabled legacy Darkel service has a 32-bit slot mask.
 for(int i=0;i<32;++i)if(Owned(p,i))out->ordinary_owned|=1u<<i;
 if(CDarkel::FrenzyOnGoing())out->flags|=RE3_DW_FRENZY;if(p->m_pPointGunAt || p->bDontAllowWeaponChange || p->m_nPedState==PED_ATTACK || p->m_nPedState==PED_AIM_GUN || p->m_nPedState==PED_FIGHT)out->flags|=RE3_DW_BLOCKED;
 const auto mode=TheCamera.PlayerWeaponMode.Mode;if(mode==CCam::MODE_M16_1STPERSON || mode==CCam::MODE_SNIPER || mode==CCam::MODE_ROCKETLAUNCHER || mode==CCam::MODE_M16_1STPERSON_RUNABOUT || mode==CCam::MODE_SNIPER_RUNABOUT || mode==CCam::MODE_ROCKETLAUNCHER_RUNABOUT)out->flags|=RE3_DW_CAMERA_BLOCKED;
 auto*pad=CPad::GetPad(0);if(pad->CycleWeaponRightJustDown())out->flags|=RE3_DW_RIGHT;if(pad->CycleWeaponLeftJustDown())out->flags|=RE3_DW_LEFT;if(CTimer::GetIsPaused())out->flags|=RE3_DW_PAUSED;if(CCutsceneMgr::IsCutsceneProcessing())out->flags|=RE3_DW_CUTSCENE;if(p->DyingOrDead())out->flags|=RE3_DW_DEAD;if(p->bInVehicle)out->flags|=RE3_DW_IN_VEHICLE;return 1;
}
int32_t Ammo(void*,uint32_t kind){return Kind(kind)?std::max(0,weapons[kind-1].m_nAmmoTotal):0;}
void Initialise(void*,uint32_t kind,int32_t ammo){if(Kind(kind) && ammo>=0 && ammo<=999)weapons[kind-1].Initialise(eWeaponType(Base(kind)),ammo);}
uint32_t ModelReady(void*,uint32_t kind,const Re3DarkelModelFiles*){return Kind(kind) && Re3DarkelRewardModelReady(int(kind)-1)?1u:0u;}
void Detach(void*,uint32_t kind){if(auto*p=FindPlayerPed())if(Kind(kind))p->RemoveWeaponModel(CWeaponInfo::GetWeaponInfo(eWeaponType(Base(kind)))->m_nModelId);}
uint32_t Equip(void*,uint32_t kind){auto*p=FindPlayerPed();if(!p || !Kind(kind))return 0;p->RemoveWeaponModel(CWeaponInfo::GetWeaponInfo(p->GetWeapon()->m_eWeaponType)->m_nModelId);if(p->m_nPedState==PED_SNIPER_MODE)p->RestorePreviousState();p->ClearWeaponTarget();TheCamera.ClearPlayerWeaponMode();p->m_currentWeapon=p->m_nSelectedWepSlot=Base(kind);auto&w=weapons[kind-1];w.Reload();p->AddWeaponModel(CWeaponInfo::GetWeaponInfo(w.m_eWeaponType)->m_nModelId);return 1;}
void Ordinary(void*,int32_t slot){if(slot<0 || slot>=WEAPONTYPE_TOTAL_INVENTORY_WEAPONS)return;if(auto*p=FindPlayerPed()){p->MakeChangesForNewWeapon(slot);p->m_nSelectedWepSlot=slot;}}
void CancelThrow(void*){Re3DarkelCancelJarThrow();}
CPickup* Pickup(int32_t handle){if(handle<0 || uint16(handle)>=NUMPICKUPS)return nullptr;const int slot=CPickups::GetActualPickupIndex(handle);return slot>=0?&CPickups::aPickUps[slot]:nullptr;}
uint32_t PickupAlive(void*,int32_t handle){return Pickup(handle)?1u:0u;}
void PickupRemove(void*,int32_t handle){if(Pickup(handle))CPickups::RemovePickUp(handle);}
int32_t PickupCreate(void*,uint32_t kind,const Re3DarkelPoint*at,uint32_t amount){if(!Kind(kind) || !at || amount>999)return -1;const int model=CWeaponInfo::GetWeaponInfo(eWeaponType(Base(kind)))->m_nModelId;CStreaming::RequestModel(model,0);CStreaming::LoadAllRequestedModels(false);if(!CStreaming::HasModelLoaded(model))return -1;
 CVector pos(at->x,at->y,at->z);CColPoint hit{};CEntity*surface=nullptr;if(!CWorld::ProcessVerticalLine(pos+CVector(0,0,1),pos.z-6,hit,surface,true,false,false,true,false,false,nullptr) || hit.normal.z<.8f || std::abs(hit.point.z-pos.z)>4.f)return -1;pos.z=hit.point.z+.65f;if(CWorld::TestSphereAgainstWorld(pos,.4f,nullptr,true,false,false,true,false,false))return -1;return CPickups::GenerateNewOne(pos,model,PICKUP_ON_STREET,amount);
}
void PickupSound(void*,int32_t handle){if(auto*p=Pickup(handle))DMAudio.PlayFrontEndSound(SOUND_PICKUP_WEAPON,p->m_eModelIndex-MI_GRENADE);}
const Re3DarkelWeaponHost host{sizeof(host),1,nullptr,Frame,Ammo,Initialise,ModelReady,Equip,Ordinary,Detach,CancelThrow,PickupAlive,PickupRemove,PickupCreate,PickupSound};
}
const Re3DarkelWeaponHost* Re3DarkelWeaponNative(){return &host;}
uint32_t Re3DarkelSelectedWeapon(){const auto*s=Re3DarkelWeapons();return s?s->selected(s->user,&host):0;}
int Re3DarkelWeaponAmmo(uint32_t kind){return Ammo(nullptr,kind);}
CWeapon* Re3DarkelCurrentWeapon(CPed*ped,CWeapon*ordinary){if(!ped || ped!=FindPlayerPed())return ordinary;const auto*s=Re3DarkelWeapons();if(!s)return ordinary;const auto token=Re3DarkelPedToken(ped);const auto kind=s->current(s->user,&token,ped->m_currentWeapon);return Kind(kind)?&weapons[kind-1]:ordinary;}
void Re3DarkelBeforeWeaponSelect(CPed*ped){if(ped)if(const auto*s=Re3DarkelWeapons()){const auto token=Re3DarkelPedToken(ped);s->before_select(s->user,&host,&token);}}
void Re3DarkelWeaponsCleared(CPed*ped){if(ped)if(const auto*s=Re3DarkelWeapons()){const auto token=Re3DarkelPedToken(ped);s->cleared(s->user,&host,&token);}}
bool Re3DarkelWeaponSwitch(CPlayerPed*ped,CPad*){const auto*s=Re3DarkelWeapons();return ped && ped==FindPlayerPed() && s && s->switch_weapon(s->user,&host);}
void Re3DarkelWeaponsUpdate(uint32_t completed){if(const auto*s=Re3DarkelWeapons())s->update(s->user,&host,completed);}
void Re3DarkelWeaponsReset(){if(const auto*s=Re3DarkelWeapons())s->reset(s->user,&host);Re3DarkelRewardModelsReset();Re3DarkelWeaponIconsShutdown();}
void Re3DarkelWeaponsPrepareSave(){if(const auto*s=Re3DarkelWeapons())s->prepare_save(s->user,&host);}
void Re3DarkelWeaponsAfterSave(){if(const auto*s=Re3DarkelWeapons())s->after_save(s->user,&host);}
void Re3DarkelGrantWeapon(uint32_t kind,int amount){if(const auto*s=Re3DarkelWeapons())s->grant(s->user,&host,kind,amount);}
void Re3DarkelLoadWeaponAmmo(int jars,int rockets,uint32_t selection){if(const auto*s=Re3DarkelWeapons()){s->load(s->user,&host,jars,rockets);if(selection)s->equip(s->user,&host,selection);}}
void Re3DarkelReward(int job){if(const auto*s=Re3DarkelWeapons())s->reward(s->user,&host,job);}
const Re3DarkelModelFiles* Re3DarkelWeaponFiles(uint32_t kind){const auto*s=Re3DarkelWeapons();return s?s->model_files(s->user,kind):nullptr;}
bool Re3DarkelCollectReward(CPickup*pickup,CPlayerPed*player){if(!pickup || player!=FindPlayerPed())return false;const auto*s=Re3DarkelWeapons();if(!s)return false;for(int i=0;i<NUMPICKUPS;++i)if(&CPickups::aPickUps[i]==pickup)return s->collect(s->user,&host,int32_t(uint32_t(i)|(uint32_t(CPickups::aPickUps[i].m_nIndex)<<16)))!=0;return false;}
uint32_t Re3DarkelPickupKind(CEntity*entity){if(!entity)return 0;const auto*s=Re3DarkelWeapons();if(!s)return 0;for(int i=0;i<NUMPICKUPS;++i)if(CPickups::aPickUps[i].m_pObject==entity)return s->pickup_kind(s->user,int32_t(uint32_t(i)|(uint32_t(CPickups::aPickUps[i].m_nIndex)<<16)));return 0;}
void Re3DarkelPickupModel(CEntity*entity){const auto kind=Re3DarkelPickupKind(entity);if(Kind(kind))Re3DarkelRewardEntityModel(entity,int(kind)-1);}
const char* Re3DarkelWeaponIconFile(){const auto*s=Re3DarkelWeapons();return s?s->icon_file(s->user):nullptr;}
const char* Re3DarkelWeaponIconName(){const auto*s=Re3DarkelWeapons();return s?s->icon_name(s->user,Re3DarkelSelectedWeapon()):nullptr;}
namespace {std::array<uint64_t,2> iconTextures{};}
bool Re3DarkelWeaponIcon(const CRect&rect,const CRGBA&colour){try{
 const auto kind=Re3DarkelSelectedWeapon();if(!Kind(kind))return false;const auto*canvas=Re3MenuCanvas();if(!canvas)return false;auto&texture=iconTextures[kind-1];
 if(!texture){const auto*file=Re3DarkelWeaponIconFile();const auto*name=Re3DarkelWeaponIconName();if(!file || !name)return false;Re3MenuImage image{};image.size=sizeof(image);const auto lease=canvas->image_open(canvas->user,file,name,0,&image);if(!lease)return false;
  struct Close{const Re3MenuHost*host;uint64_t lease;~Close(){host->image_close(host->user,lease);}}close{canvas,lease};
  if(!image.width || !image.height || image.width>2048 || image.height>2048 || image.stride<image.width*4 || image.stride>8192)return false;const auto bytes=image.stride*image.height;std::vector<uint8_t>pixels(bytes);
  if(!canvas->image_read(canvas->user,lease,pixels.data(),bytes,image.stride))return false;texture=canvas->texture_create(canvas->user,pixels.data(),image.width,image.height,image.stride);if(!texture)return false;
 }
 const Re3MenuQuad quad{rect.left,rect.top,rect.right,rect.bottom,0,0,1,1,{colour.r,colour.g,colour.b,colour.a}};canvas->texture_draw(canvas->user,texture,&quad);return true;
 }catch(...){return false;}}
void Re3DarkelWeaponIconsShutdown(){const auto*canvas=Re3MenuCanvas();if(canvas)for(auto&texture:iconTextures){if(texture)canvas->texture_close(canvas->user,texture);texture=0;}}
