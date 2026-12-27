#ifndef RE3_TRAINER_SERVICE_H
#define RE3_TRAINER_SERVICE_H
#include <stdint.h>
#include "CharacterService.h"
#include "MissionFlowService.h"
#include "DarkelWeaponService.h"
#include "TutorialService.h"
typedef struct Re3TrainerVertex {float x,y,u,v;uint8_t r,g,b,a;} Re3TrainerVertex;
typedef struct Re3TrainerFrame {uint32_t size,focused,modifiers,mouse_buttons;float width,height,delta,mouse_x,mouse_y;uint8_t keys[256];} Re3TrainerFrame;
enum Re3TrainerEventKind {RE3_TRAINER_KEY=0,RE3_TRAINER_TEXT=1,RE3_TRAINER_WHEEL=2,RE3_TRAINER_FOCUS=3};
typedef struct Re3TrainerEvent {uint32_t size,kind,key,modifiers,down,repeat,focused;float wheel_x,wheel_y;} Re3TrainerEvent;
enum Re3TrainerValueType {RE3_TRAINER_S8=0,RE3_TRAINER_U8=1,RE3_TRAINER_S16=2,RE3_TRAINER_U16=3,RE3_TRAINER_S32=4,RE3_TRAINER_U32=5,RE3_TRAINER_S64=6,RE3_TRAINER_U64=7,RE3_TRAINER_FLOAT=8,RE3_TRAINER_DOUBLE=9,RE3_TRAINER_COMMAND=10};
typedef struct Re3TrainerEntry {uint32_t size,type,revision,wrap,choices,has_value,has_action;uint64_t token;double step,minimum,maximum;uint8_t value[8];char group[128],name[192];} Re3TrainerEntry;
enum Re3TrainerPlayerFlags {RE3_TRAINER_PLAYER=1,RE3_TRAINER_CONTROL=2,RE3_TRAINER_VEHICLE=4,RE3_TRAINER_CAR=8,RE3_TRAINER_NO_WANTED=16,RE3_TRAINER_INVINCIBLE=32,RE3_TRAINER_HOSPITAL=64,RE3_TRAINER_PHOTO=128};
typedef struct Re3TrainerPlayer {uint32_t size,flags;uint64_t wanted_identity;int32_t wanted,story_wanted;float health,armour,foot_offset;Re3CharacterVector position;} Re3TrainerPlayer;
enum Re3TrainerAction {RE3_TRAINER_HEALTH=0,RE3_TRAINER_ARMOUR=1,RE3_TRAINER_WANTED=2,RE3_TRAINER_HOSPITAL_BONUS=3,RE3_TRAINER_WEAPON=4,RE3_TRAINER_CLEAR_WEAPONS=5,RE3_TRAINER_TELEPORT=6,RE3_TRAINER_HEADING=7,RE3_TRAINER_PHOTO_MODE=8};
typedef struct Re3TrainerActionData {uint32_t size,operation;int32_t a,b,c;float scalar;Re3CharacterVector position;} Re3TrainerActionData;
typedef struct Re3TrainerSurface {uint32_t found,water;float z,normal_z,water_z;} Re3TrainerSurface;
enum Re3TrainerIcon {RE3_TRAINER_FIST=0,RE3_TRAINER_WEAPON_ICON=1,RE3_TRAINER_COPCAR=2,RE3_TRAINER_NORTH=3,RE3_TRAINER_CENTRE=4,RE3_TRAINER_SPRAY=5,RE3_TRAINER_SNIPER=6,RE3_TRAINER_SAVE=7,RE3_TRAINER_JOEY=8,RE3_TRAINER_PAGER_ICON=9,RE3_TRAINER_LUIGI=10};
/* All engine objects, native addresses and trigger functions remain host-owned.
 * The campaign owns its ImGui context. Only copied pixels/vertices/value bytes,
 * opaque texture/entry leases, POD input and bounded engine operations cross. */
typedef struct Re3TrainerHost {
    uint32_t size;void* user;
    uint64_t (*texture)(void*,const uint8_t*,uint32_t width,uint32_t height,uint32_t stride);
    void (*release_texture)(void*,uint64_t);
    uint64_t (*icon)(void*,uint32_t);
    void (*triangles)(void*,uint64_t,const Re3TrainerVertex*,uint32_t count);
    uint32_t (*entry)(void*,uint32_t index,Re3TrainerEntry*);
    uint32_t (*entry_text)(void*,uint64_t,uint32_t,char*,uint32_t);
    uint32_t (*write)(void*,uint64_t,uint32_t revision,const uint8_t*,uint32_t bytes);
    void (*fire)(void*,uint64_t,uint32_t revision);
    uint32_t (*player)(void*,Re3TrainerPlayer*);
    uint32_t (*action)(void*,const Re3TrainerActionData*);
    uint32_t (*owned_weapon)(void*,int32_t);
    int32_t (*scene)(void*,const Re3CharacterVector*,int32_t restore_level);
    uint32_t (*surface)(void*,const Re3CharacterVector*,float up,float down,Re3TrainerSurface*);
    uint32_t (*world_location)(void*,int32_t,Re3CharacterVector*);
    const Re3MissionFlowHost* mission_flow;
    const Re3DarkelMissionHost* darkel_missions;
    const Re3DarkelWeaponHost* darkel_weapons;
    const Re3TutorialHost* tutorials;
} Re3TrainerHost;
typedef struct Re3TrainerService {
    uint32_t size,version;void* user;
    void (*process)(void*,const Re3TrainerHost*);
    void (*render)(void*,const Re3TrainerHost*,const Re3TrainerFrame*);
    uint32_t (*event)(void*,const Re3TrainerEvent*);
    uint32_t (*opened)(void*);
    void (*show)(void*,int32_t page);
    void (*close)(void*);
    void (*release)(void*,const Re3TrainerHost*);
    int32_t (*wanted_cap)(void*,uint64_t identity,int32_t story_cap,int32_t current_level,uint32_t alive);
} Re3TrainerService;
#endif
