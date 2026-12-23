#ifndef RE3_DARKEL_WEAPON_SERVICE_H
#define RE3_DARKEL_WEAPON_SERVICE_H
#include "DarkelService.h"
enum Re3DarkelWeaponKind {RE3_DW_NONE=0,RE3_DW_JAR=1,RE3_DW_LAUNCHER=2};
enum Re3DarkelWeaponFlags {RE3_DW_FRENZY=1,RE3_DW_BLOCKED=2,RE3_DW_CAMERA_BLOCKED=4,RE3_DW_RIGHT=8,RE3_DW_LEFT=16,RE3_DW_PAUSED=32,RE3_DW_CUTSCENE=64,RE3_DW_DEAD=128,RE3_DW_IN_VEHICLE=256};
typedef struct Re3DarkelWeaponFrame {
 uint32_t size,now,flags;Re3DarkelToken player;Re3DarkelPoint position;
 int32_t current,pending,jar_base,launcher_base;uint32_t ordinary_owned;
} Re3DarkelWeaponFrame;
typedef struct Re3DarkelModelFiles {uint32_t size;const char* geometry;const char* dictionary;float release_offset[3];} Re3DarkelModelFiles;
typedef struct Re3DarkelWeaponHost {
 uint32_t size,version;void* user;
 uint32_t (*frame)(void*,Re3DarkelWeaponFrame*);
 int32_t (*ammo)(void*,uint32_t kind);
 void (*initialise)(void*,uint32_t kind,int32_t ammo);
 uint32_t (*model_ready)(void*,uint32_t kind,const Re3DarkelModelFiles*);
 uint32_t (*equip)(void*,uint32_t kind);
 void (*ordinary)(void*,int32_t native_slot);
 void (*detach_model)(void*,uint32_t kind);
 void (*cancel_throw)(void*);
 uint32_t (*pickup_alive)(void*,int32_t handle);
 void (*pickup_remove)(void*,int32_t handle);
 int32_t (*pickup_create)(void*,uint32_t kind,const Re3DarkelPoint*,uint32_t amount);
 void (*pickup_sound)(void*,int32_t handle);
} Re3DarkelWeaponHost;
typedef struct Re3DarkelWeaponService {
 uint32_t size,version;void* user;
 uint32_t (*current)(void*,const Re3DarkelToken*,int32_t native_slot);
 uint32_t (*selected)(void*,const Re3DarkelWeaponHost*);
 uint32_t (*equip)(void*,const Re3DarkelWeaponHost*,uint32_t kind);
 uint32_t (*cycle)(void*,const Re3DarkelWeaponHost*,int32_t direction);
 uint32_t (*switch_weapon)(void*,const Re3DarkelWeaponHost*);
 void (*before_select)(void*,const Re3DarkelWeaponHost*,const Re3DarkelToken*);
 void (*cleared)(void*,const Re3DarkelWeaponHost*,const Re3DarkelToken*);
 void (*grant)(void*,const Re3DarkelWeaponHost*,uint32_t kind,int32_t amount);
 void (*load)(void*,const Re3DarkelWeaponHost*,int32_t jars,int32_t rockets);
 void (*update)(void*,const Re3DarkelWeaponHost*,uint32_t completed);
 void (*prepare_save)(void*,const Re3DarkelWeaponHost*);
 void (*after_save)(void*,const Re3DarkelWeaponHost*);
 void (*reset)(void*,const Re3DarkelWeaponHost*);
 uint32_t (*collect)(void*,const Re3DarkelWeaponHost*,int32_t pickup_handle);
 uint32_t (*pickup_kind)(void*,int32_t pickup_handle);
 const Re3DarkelModelFiles* (*model_files)(void*,uint32_t kind);
 const char* (*icon_file)(void*);
 const char* (*icon_name)(void*,uint32_t kind);
 void (*reward)(void*,const Re3DarkelWeaponHost*,int32_t job);
} Re3DarkelWeaponService;
#endif
