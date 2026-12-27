#ifndef RE3_DARKEL_REWARD_SERVICE_H
#define RE3_DARKEL_REWARD_SERVICE_H
#include "DarkelWeaponService.h"
#include "DarkelMissionService.h"
#include "MenuService.h"
enum Re3DarkelRewardFlags {RE3_DR_CONTROLS=1,RE3_DR_TRAINER=2,RE3_DR_MENU=4,RE3_DR_ACTION=8};
enum Re3DarkelParticleKind {RE3_DR_WATER=0,RE3_DR_SHARD=1,RE3_DR_STEAM=2};
typedef struct Re3DarkelParticle {uint32_t kind;Re3DarkelPoint position,velocity;float size;uint8_t r,g,b,a,instance_alpha;uint32_t lifetime;} Re3DarkelParticle;
typedef struct Re3DarkelRewardFrame {
 uint32_t size,flags;Re3DarkelWeaponFrame weapon;Re3DarkelToken vehicle;
 Re3DarkelPoint forward,vehicle_forward,hand;uint32_t hand_valid,throw_animation,projectile_capacity;
 float throw_time,throw_fire_time;
} Re3DarkelRewardFrame;
typedef void (*Re3DarkelPedConsumer)(void*,const Re3DarkelPed*);
enum Re3DarkelHelpFont {RE3_DR_HELP_BANK=0};
typedef struct Re3DarkelHelpStyle {
 uint32_t size;float x,y,width,scale_x,scale_y;
 uint32_t font,alignment,shadow;Re3MenuColour colour,shadow_colour;
} Re3DarkelHelpStyle;
typedef struct Re3DarkelRewardHost {
 uint32_t size,version;void* user;
 const Re3DarkelWeaponHost* weapons;const Re3DarkelMissionHost* missions;const Re3DarkelGasHost* gas;
 uint32_t (*frame)(void*,Re3DarkelRewardFrame*);
 uint64_t (*launch)(void*,const Re3DarkelPoint*,float power);
 uint32_t (*throw_begin)(void*,float blend,float* length);
 void (*particle)(void*,const Re3DarkelParticle*);
 void (*enumerate_peds)(void*,Re3DarkelPedConsumer,void*);
 uint32_t (*find_car)(void*,int32_t model,const Re3DarkelPoint*,float distance,const Re3DarkelPlacement*,Re3DarkelToken*);
 uint32_t (*spawn_car)(void*,int32_t model,const Re3DarkelPoint*,const Re3DarkelPlacement*,Re3DarkelToken*);
 uint32_t (*car)(void*,const Re3DarkelToken*,Re3DarkelCar*);
 void (*remove_projectile)(void*,uint64_t);
} Re3DarkelRewardHost;
typedef struct Re3DarkelRewardService {
 uint32_t size,version;void* user;
 void (*update)(void*,const Re3DarkelRewardHost*);
 void (*reset)(void*,const Re3DarkelRewardHost*);
 uint32_t (*use_jar)(void*,const Re3DarkelRewardHost*);
 uint32_t (*fire_jar)(void*,const Re3DarkelRewardHost*,float power);
 void (*cancel_throw)(void*,const Re3DarkelRewardHost*);
 uint32_t (*jar_in_hand)(void*,const Re3DarkelRewardHost*);
 void (*projectile_created)(void*,uint32_t slot,uint64_t identity,uint32_t player_rocket,uint32_t selected);
 void (*projectile_clear)(void*,uint32_t slot);
 void (*projectile_forget)(void*);
 uint32_t (*projectile_kind)(void*,uint64_t identity);
 uint32_t (*jar_burst)(void*,const Re3DarkelRewardHost*,uint64_t,const Re3DarkelPoint*);
 void (*rocket_begin)(void*,uint64_t);
 void (*rocket_direct)(void*,uint32_t player,uint32_t selected);
 void (*rocket_end)(void*);
 void (*rocket_scale)(void*,uint32_t player,uint32_t rocket,float* radius,float* power);
 float (*defence)(void*,uint32_t player,uint32_t explosion_or_fall,uint32_t completed,float damage);
 const char* (*help)(void*,const Re3DarkelRewardHost*);
 uint32_t (*trail_colour)(void*,uint64_t identity,Re3MenuColour*);
 uint32_t (*help_style)(void*,float width,float height,float native_scale_x,float native_scale_y,Re3DarkelHelpStyle*);
} Re3DarkelRewardService;
#endif
