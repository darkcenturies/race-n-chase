#include "common.h"
#include "DarkelHost.h"
#include "DarkelRewardHost.h"
#include "DarkelRewardService.h"
#include "DarkelWeaponHost.h"
#include "DarkelMissionHost.h"
#include "TrainerHost.h"
#include "DarkelRewardModelHost.h"
#include "PlayerPed.h"
#include "World.h"
#include "Pools.h"
#include "Ped.h"
#include "Projectile.h"
#include "ProjectileInfo.h"
#include "Particle.h"
#include "Pad.h"
#include "Timer.h"
#include "CutsceneMgr.h"
#include "Explosion.h"
#include "Automobile.h"
#include "Font.h"
#include "Frontend.h"
#include "AnimManager.h"
#include "RpAnimBlend.h"
#include "WeaponInfo.h"
#include "AnimBlendAssociation.h"
#include "Streaming.h"
#include "ModelIndices.h"
#include <array>
#include <vector>
#include "Pickups.h"
#include <cmath>
namespace {
using Token=Re3DarkelToken;using Point=Re3DarkelPoint;
struct ProjectileToken{uint64_t identity=0;CProjectile*pointer=nullptr;};std::array<ProjectileToken,NUM_PROJECTILES> projectileTokens{};uint64_t nextIdentity=0;
const Re3DarkelRewardService* Service(){const auto*d=Re3CampaignDarkel();if(!d || !d->rewards)return nullptr;const auto*s=d->rewards;return s->size>=sizeof(*s) && s->version==1?s:nullptr;}
Token CarToken(CVehicle*c){return {CPools::GetVehicleRef(c),RE3_DARKEL_CAR,uint64_t(reinterpret_cast<uintptr_t>(c))};}
Point Copy(const CVector&p){return {p.x,p.y,p.z};}
bool Finite(const Point&p){return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);}
uint64_t Identity(CEntity*entity){if(!entity)return 0;for(int i=0;i<NUM_PROJECTILES;++i)if(CProjectileInfo::GetProjectileInfo(i)->m_bInUse && CProjectileInfo::ms_apProjectile[i]==entity && projectileTokens[i].pointer==entity)return projectileTokens[i].identity;return 0;}
uint32_t Frame(void*,Re3DarkelRewardFrame*out){if(!out || out->size<sizeof(*out))return 0;*out={};out->size=sizeof(*out);out->weapon.size=sizeof(out->weapon);const auto*w=Re3DarkelWeaponNative();if(!w->frame(w->user,&out->weapon))return 0;auto*p=FindPlayerPed();if(!p)return 0;
 out->forward=Copy(p->GetForward());CVector hand{};out->hand_valid=Re3DarkelJarHandPosition(p,hand);out->hand=Copy(hand);
 if(auto*vehicle=FindPlayerVehicle()){out->vehicle=CarToken(vehicle);out->vehicle_forward=Copy(vehicle->GetForward());}
 if(CPad::GetPad(0)->DisablePlayerControls)out->flags|=RE3_DR_CONTROLS;if(CPad::GetPad(0)->GetCharJustDown('E'))out->flags|=RE3_DR_ACTION;if(FrontEndMenuManager.m_bMenuActive)out->flags|=RE3_DR_MENU;
 if(Re3TrainerIsOpen())out->flags|=RE3_DR_TRAINER;
 if(p->m_rwObject)if(auto*a=RpAnimBlendClumpGetAssociation(p->GetClump(),ANIM_STD_WEAPON_THROW)){out->throw_animation=1;out->throw_time=a->currentTime;}
 out->throw_fire_time=CWeaponInfo::GetWeaponInfo(WEAPONTYPE_MOLOTOV)->m_fAnim2FrameFire;for(int i=0;i<NUM_PROJECTILES;++i)out->projectile_capacity+=!CProjectileInfo::GetProjectileInfo(i)->m_bInUse;return 1;
}
void RemoveProjectile(void*,uint64_t id){if(!id)return;for(int i=0;i<NUM_PROJECTILES;++i)if(projectileTokens[i].identity==id && CProjectileInfo::GetProjectileInfo(i)->m_bInUse && CProjectileInfo::ms_apProjectile[i]==projectileTokens[i].pointer){CProjectileInfo::RemoveProjectileWithoutExplosion(i);projectileTokens[i]={};return;}}
uint64_t Launch(void*,const Point*at,float power){auto*p=FindPlayerPed();if(!p || !at || !Finite(*at) || !std::isfinite(power))return 0;std::array<bool,NUM_PROJECTILES> occupied{};for(int i=0;i<NUM_PROJECTILES;++i)occupied[i]=CProjectileInfo::GetProjectileInfo(i)->m_bInUse;
 if(!CProjectileInfo::AddProjectile(p,WEAPONTYPE_MOLOTOV,CVector(at->x,at->y,at->z),power))return 0;
 for(int i=0;i<NUM_PROJECTILES;++i)if(!occupied[i] && CProjectileInfo::GetProjectileInfo(i)->m_bInUse){const auto id=Identity(CProjectileInfo::ms_apProjectile[i]);if(id && Re3DarkelJarProjectileModel(CProjectileInfo::ms_apProjectile[i]))return id;CProjectileInfo::RemoveProjectileWithoutExplosion(i);projectileTokens[i]={};return 0;}return 0;
}
uint32_t ThrowBegin(void*,float blend,float*length){auto*p=FindPlayerPed();if(!p || !p->m_rwObject || !length || !std::isfinite(blend) || blend<=0 || blend>100)return 0;CStreaming::RequestModel(MI_MOLOTOV,0);CStreaming::LoadAllRequestedModels(false);if(!CStreaming::HasModelLoaded(MI_MOLOTOV))return 0;auto*a=CAnimManager::BlendAnimation(p->GetClump(),ASSOCGRP_STD,ANIM_STD_WEAPON_THROW,blend);if(!a || !a->hierarchy)return 0;a->Start(0);a->flags|=ASSOC_FADEOUTWHENDONE|ASSOC_DELETEFADEDOUT;*length=a->hierarchy->totalLength;return 1;}
void Particle(void*,const Re3DarkelParticle*p){if(!p || !Finite(p->position) || !Finite(p->velocity) || !std::isfinite(p->size) || p->size<=0 || p->size>100 || p->lifetime>60000)return;const tParticleType types[]={PARTICLE_WATER,PARTICLE_SHARD,PARTICLE_STEAM2};if(p->kind>=3)return;
 if(auto*particle=CParticle::AddParticle(types[p->kind],CVector(p->position.x,p->position.y,p->position.z),CVector(p->velocity.x,p->velocity.y,p->velocity.z),nullptr,p->size,RwRGBA{p->r,p->g,p->b,p->a},0,0,0,p->lifetime))if(p->kind==RE3_DR_STEAM)particle->m_nAlpha=p->instance_alpha;
}
void Enumerate(void*,Re3DarkelPedConsumer consumer,void*user){if(!consumer)return;auto*pool=CPools::GetPedPool();if(pool)for(int i=0;i<pool->GetSize();++i)if(auto*p=pool->GetSlot(i)){const auto facts=Re3DarkelPedFacts(p);consumer(user,&facts);}}
uint32_t FindCar(void*,int32_t model,const Point*at,float distance,const Re3DarkelPlacement*filter,Token*out){if(!filter || !at || !out || !Finite(*at) || !std::isfinite(distance) || distance<=0)return 0;auto*pool=CPools::GetVehiclePool();if(pool)for(int i=0;i<pool->GetSize();++i){auto*c=pool->GetSlot(i);if(c && c->IsCar() && c->GetModelIndex()==model && c->VehicleCreatedBy==((filter->flags&RE3_DM_AMBIENT_CAR)?RANDOM_VEHICLE:MISSION_VEHICLE) && (!(filter->flags&RE3_DM_BULLET_PROOF)||c->bBulletProof) && (!(filter->flags&RE3_DM_FIRE_PROOF)||c->bFireProof) && (!(filter->flags&RE3_DM_FIXED_COLOUR)||(c->m_currentColour1==filter->colour1&&c->m_currentColour2==filter->colour2)) && Distance2D(c->GetPosition(),CVector(at->x,at->y,at->z))<distance){*out=CarToken(c);return 1;}}return 0;}
uint32_t SpawnCar(void*,int32_t model,const Point*at,const Re3DarkelPlacement*p,Token*out){return Re3DarkelSpawnRewardCar(model,at,p,out);}
uint32_t Car(void*,const Token*t,Re3DarkelCar*out){const auto*h=Re3DarkelMissionNative();return h->car(h->user,t,out);}
Re3DarkelRewardHost host{};
const Re3DarkelRewardHost* Native(){host={sizeof(host),1,nullptr,Re3DarkelWeaponNative(),Re3DarkelMissionNative(),Re3DarkelGasNative(),Frame,Launch,ThrowBegin,Particle,Enumerate,FindCar,SpawnCar,Car,RemoveProjectile};return &host;}
}
void Re3DarkelRewardsUpdate(){if(const auto*s=Service())s->update(s->user,Native());}
void Re3DarkelRewardsReset(){if(const auto*s=Service())s->reset(s->user,Native());projectileTokens={};}
bool Re3DarkelUseJar(){const auto*s=Service();return s && s->use_jar(s->user,Native());}
void Re3DarkelCancelJarThrow(){if(const auto*s=Service())s->cancel_throw(s->user,Native());}
bool Re3DarkelJarInHand(){const auto*s=Service();return s && s->jar_in_hand(s->user,Native());}
bool Re3DarkelFireJar(CEntity*shooter,float power){const auto*s=Service();return shooter==FindPlayerPed() && s && s->fire_jar(s->user,Native(),power);}
bool Re3DarkelJarBurst(CProjectile*projectile){const auto*s=Service();const auto id=Identity(projectile);if(!s || !id)return false;const auto position=Copy(projectile->GetPosition());return s->jar_burst(s->user,Native(),id,&position)!=0;}
namespace {
// The object pool can be expanded. Store slot generations and native handles,
// never object or provider pointers. Rebuild once per visibility pass, even
// when paused or constructing a second camera during the same timer tick.
struct RenderOwner {
    int reference=-1;
    int projectile=-1;
    uint64_t identity=0;
    int pickup=-1;
    uint16 pickupGeneration=0;
};
std::vector<RenderOwner> renderOwners;
RenderOwner* Owner(CObject* object,bool insert){
    auto* pool=CPools::GetObjectPool();
    if(!pool || !pool->IsValidPointer(object))return nullptr;
    const auto index=pool->GetJustIndex_NoFreeAssert(object);
    if(index<0 || size_t(index)>=renderOwners.size())return nullptr;
    auto& owner=renderOwners[index];
    const int reference=pool->GetIndex(object);
    if(insert)owner.reference=reference;
    return owner.reference==reference?&owner:nullptr;
}
}
void Re3DarkelPrepareRenderModels(){
    renderOwners.clear();
    auto* pool=CPools::GetObjectPool();
    if(!pool || pool->GetSize()<=0)return;
    const bool jars=Service()!=nullptr;
    const bool pickups=Re3DarkelWeapons()!=nullptr;
    if(!jars && !pickups)return;
    renderOwners.resize(size_t(pool->GetSize()));
    if(jars)for(int slot=0;slot<NUM_PROJECTILES;++slot){
        const auto& token=projectileTokens[slot];
        if(!token.identity || !token.pointer || token.pointer!=CProjectileInfo::ms_apProjectile[slot] ||
           !CProjectileInfo::GetProjectileInfo(slot)->m_bInUse)continue;
        if(auto* owner=Owner(token.pointer,true);owner && owner->projectile<0){
            owner->projectile=slot;
            owner->identity=token.identity;
        }
    }
    if(pickups)for(int slot=0;slot<NUMPICKUPS;++slot){
        const auto& pickup=CPickups::aPickUps[slot];
        if(!pickup.m_pObject)continue;
        if(auto* owner=Owner(pickup.m_pObject,true);owner && owner->pickup<0){
            owner->pickup=slot;
            owner->pickupGeneration=pickup.m_nIndex;
        }
    }
}
bool Re3DarkelRenderPickupHandle(CEntity* entity,int& handle){
    if(renderOwners.empty() || !entity || !entity->IsObject())return false;
    const auto* owner=Owner(static_cast<CObject*>(entity),false);
    if(!owner || owner->pickup<0)return false;
    const auto& pickup=CPickups::aPickUps[owner->pickup];
    if(pickup.m_pObject!=entity || pickup.m_nIndex!=owner->pickupGeneration)return false;
    handle=int32_t(uint32_t(owner->pickup)|(uint32_t(pickup.m_nIndex)<<16));
    return true;
}
void Re3DarkelJarRenderModel(CEntity* entity){
    if(renderOwners.empty() || !entity || !entity->IsObject())return;
    const auto* owner=Owner(static_cast<CObject*>(entity),false);
    if(!owner || owner->projectile<0)return;
    const int slot=owner->projectile;
    const auto& token=projectileTokens[slot];
    if(token.pointer!=entity || token.identity!=owner->identity ||
       CProjectileInfo::ms_apProjectile[slot]!=entity || !CProjectileInfo::GetProjectileInfo(slot)->m_bInUse)return;
    const auto* s=Service();
    if(s && s->projectile_kind(s->user,token.identity)==RE3_DW_JAR)Re3DarkelRewardEntityModel(entity,0);
}
void Re3DarkelClearJarSlot(int slot){if(slot<0 || slot>=NUM_PROJECTILES)return;projectileTokens[slot]={};if(const auto*s=Service())s->projectile_clear(s->user,slot);}
void Re3DarkelForgetJars(){projectileTokens={};if(const auto*s=Service())s->projectile_forget(s->user);}
void Re3DarkelProjectileCreated(int slot){if(slot<0 || slot>=NUM_PROJECTILES)return;auto*info=CProjectileInfo::GetProjectileInfo(slot);auto*p=CProjectileInfo::ms_apProjectile[slot];if(!info->m_bInUse || !p)return;if(++nextIdentity==0)++nextIdentity;projectileTokens[slot]={nextIdentity,p};if(const auto*s=Service())s->projectile_created(s->user,slot,nextIdentity,info->m_pSource==FindPlayerPed() && info->m_eWeaponType==WEAPONTYPE_ROCKETLAUNCHER,Re3DarkelSelectedWeapon());}
void Re3DarkelRocketBeginImpact(CProjectile*p){if(const auto*s=Service())s->rocket_begin(s->user,Identity(p));}
void Re3DarkelRocketEndImpact(){if(const auto*s=Service())s->rocket_end(s->user);}
void Re3DarkelRocketDirectImpact(CEntity*creator){if(const auto*s=Service())s->rocket_direct(s->user,creator==FindPlayerPed(),Re3DarkelSelectedWeapon());}
void Re3DarkelRocket(CEntity*creator,int type,float&radius,float&power){if(const auto*s=Service())s->rocket_scale(s->user,creator==FindPlayerPed(),type==EXPLOSION_ROCKET,&radius,&power);}
float Re3DarkelDefenceDamage(CPed*victim,int method,float damage){const auto*s=Service();const auto*d=Re3CampaignDarkel();if(!s || !d || !d->missions)return damage;Re3DarkelMissionStatus status{};status.size=sizeof(status);d->missions->status(d->missions->user,Re3DarkelMissionNative(),&status);return s->defence(s->user,victim==FindPlayerPed(),method==WEAPONTYPE_EXPLOSION || method==WEAPONTYPE_FALL,status.completed,damage);}
CRGBA Re3DarkelProjectileTrailColour(CEntity*entity){const auto*s=Service();const auto id=Identity(entity);Re3MenuColour colour{};return s&&id&&s->trail_colour&&s->trail_colour(s->user,id,&colour)?CRGBA(colour.r,colour.g,colour.b,colour.a):CRGBA(0,100,0,255);}
void Re3DarkelRewardsDraw(){
 const auto*s=Service();if(!s||!s->help_style)return;const auto*label=s->help(s->user,Native());if(!label||!*label)return;
 size_t length=0;while(length<128&&label[length])++length;if(length==128)return;
 Re3DarkelHelpStyle style{};style.size=sizeof(style);if(!s->help_style(s->user,SCREEN_WIDTH,SCREEN_HEIGHT,SCREEN_SCALE_X(1.f),SCREEN_SCALE_Y(1.f),&style)||style.size<sizeof(style)||style.font!=RE3_DR_HELP_BANK||style.alignment>2||style.shadow>8)return;
 for(float n:{style.x,style.y,style.width,style.scale_x,style.scale_y})if(!std::isfinite(n))return;if(style.width<=0||style.scale_x<=0||style.scale_y<=0||style.scale_x>16||style.scale_y>16)return;
 const auto saved=CFont::Details;wchar text[128]{};AsciiToUnicode(label,text);CFont::SetJustifyOff();CFont::SetRightJustifyOff();CFont::SetCentreOff();CFont::SetBackgroundOff();
 if(style.alignment==1){CFont::SetCentreOn();CFont::SetCentreSize(style.width);}else if(style.alignment==2)CFont::SetRightJustifyOn();else CFont::SetWrapx(style.x+style.width);
 CFont::SetFontStyle(FONT_BANK);CFont::SetScale(style.scale_x,style.scale_y);CFont::SetColor(CRGBA(style.colour.r,style.colour.g,style.colour.b,style.colour.a));CFont::SetDropShadowPosition(style.shadow);CFont::SetDropColor(CRGBA(style.shadow_colour.r,style.shadow_colour.g,style.shadow_colour.b,style.shadow_colour.a));CFont::PrintString(style.x,style.y,text);CFont::Details=saved;
}
