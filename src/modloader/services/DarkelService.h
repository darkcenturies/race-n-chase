#ifndef RE3_DARKEL_SERVICE_H
#define RE3_DARKEL_SERVICE_H
#include <stdint.h>
/* Synchronous engine-thread operations. Tokens are opaque identities and must
 * be revalidated by the native owner on every operation. They are never native
 * pointers a module may dereference. Paths and text are borrowed for the call. */
typedef struct Re3DarkelToken { int32_t reference; uint32_t kind; uint64_t identity; } Re3DarkelToken;
typedef struct Re3DarkelPoint { float x,y,z; } Re3DarkelPoint;
enum Re3DarkelEntityKind { RE3_DARKEL_PED=1,RE3_DARKEL_CAR=2 };
enum Re3DarkelPedFlags {
 RE3_DARKEL_PLAYER=1,RE3_DARKEL_DEAD=2,RE3_DARKEL_IN_VEHICLE=4,
 RE3_DARKEL_FIREPROOF=8,RE3_DARKEL_FIRE=16,RE3_DARKEL_MISSION_ACTOR=32,
 RE3_DARKEL_IN_CONTROL=64,RE3_DARKEL_STANDING=128,RE3_DARKEL_PAUSE_STATE=256,
 RE3_DARKEL_PANIC_STATE=512,RE3_DARKEL_CLUMP=1024
};
typedef struct Re3DarkelPed { Re3DarkelToken token; Re3DarkelPoint position; uint32_t flags; } Re3DarkelPed;
enum Re3DarkelPedAction {
 RE3_DARKEL_PED_HOLD=1,RE3_DARKEL_PED_FADE=2,RE3_DARKEL_PED_RESTORE=3,
 RE3_DARKEL_PED_PANIC=4,RE3_DARKEL_PED_RELEASE=5
};
typedef struct Re3DarkelAnimation {
 uint32_t size; const char* file; const char* block; const char* animation;
 int32_t id; float blend_speed,speed; uint32_t leave_car_until;
} Re3DarkelAnimation;
typedef struct Re3DarkelGasHost {
 uint32_t size,version; void* user;
 uint32_t (*ped)(void*,const Re3DarkelToken*,Re3DarkelPed*);
 uint32_t (*line_of_sight)(void*,const Re3DarkelPoint*,const Re3DarkelPoint*);
 float (*random)(void*,float,float);
 uint32_t (*choke)(void*,const Re3DarkelToken*,const Re3DarkelAnimation*);
 void (*action)(void*,const Re3DarkelToken*,uint32_t action,const Re3DarkelPoint*,uint32_t duration,int32_t animation_id);
 void (*log)(void*,const char*);
} Re3DarkelGasHost;

typedef struct Re3DarkelProgress {
 uint32_t size,completed; int32_t jars,rockets,selection;
} Re3DarkelProgress;
typedef struct Re3DarkelService {
 uint32_t size,version; void* user;
 uint32_t (*enabled)(void*);
 void (*gas_expose)(void*,const Re3DarkelGasHost*,const Re3DarkelPed*,const Re3DarkelPoint*,uint32_t now);
 void (*gas_update)(void*,const Re3DarkelGasHost*,uint32_t now);
 void (*gas_reset)(void*,const Re3DarkelGasHost*);
 uint32_t (*gas_phase)(void*,const Re3DarkelToken*);
 /* Native save bytes are read only by this sidecar policy. The caller supplies
  * the exact successfully written/loaded filename, never a save slot number. */
 uint32_t (*save_progress)(void*,const char*,const Re3DarkelProgress*);
 uint32_t (*load_progress)(void*,const char*,Re3DarkelProgress*);
 const struct Re3DarkelMissionService* missions;
 const struct Re3DarkelWeaponService* weapons;
 const struct Re3DarkelRewardService* rewards;
 const struct Re3DarkelSceneService* scenes;
} Re3DarkelService;
#endif
