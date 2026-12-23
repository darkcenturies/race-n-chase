#ifndef RE3_GIRLS_SERVICE_H
#define RE3_GIRLS_SERVICE_H
#include <stdint.h>
#include "CharacterService.h"
typedef struct Re3GirlsToken {int32_t reference;uint64_t identity;} Re3GirlsToken;
enum Re3GirlsFlags {RE3_GIRLS_PRESENT=1,RE3_GIRLS_ALIVE=2,RE3_GIRLS_IN_CAR=4,RE3_GIRLS_FOLLOWING=8};
typedef struct Re3GirlsPed {uint32_t flags;Re3CharacterVector position;float speed;Re3GirlsToken car;} Re3GirlsPed;
typedef struct Re3GirlsCar {uint32_t valid;Re3GirlsToken token;Re3CharacterVector position;float speed;uint32_t passengers,seats;} Re3GirlsCar;
typedef struct Re3GirlsFrame {uint32_t size,now,free_peds,free_cleanup;Re3GirlsPed player,girls[2];Re3GirlsCar car;} Re3GirlsFrame;
typedef struct Re3GirlsScript {uint32_t size,id,ip,mission,main_size,mission_flag,mission_count;char name[9];} Re3GirlsScript;
typedef struct Re3GirlsModel {int32_t model,special_slot;char special_name[16];uint32_t type;} Re3GirlsModel;
enum Re3GirlsType {RE3_GIRLS_SPECIAL=1,RE3_GIRLS_PROSTITUTE=2};
enum Re3GirlsScene {RE3_GIRLS_SCENE_BEGIN=0,RE3_GIRLS_SCENE_LOAD=1,RE3_GIRLS_SCENE_END=2};
enum Re3GirlsAction {RE3_GIRLS_RELEASE=0,RE3_GIRLS_FOLLOW=1,RE3_GIRLS_RETRY=2,RE3_GIRLS_LEAVE=3};
typedef struct Re3GirlsMarker {uint32_t id;Re3CharacterVector position;float radius;uint8_t r,g,b,a;uint16_t period;float pulse;} Re3GirlsMarker;
/* Script IDs index native VM slots; car tokens are opaque, generation-checked
 * references. Actors, streaming ownership, text storage and radar pools stay native. */
typedef struct Re3GirlsHost {
    uint32_t size;void* user;
    uint32_t (*read_mission)(void*,uint32_t offset,uint8_t*,uint32_t);
    uint32_t (*script_active)(void*,uint32_t id,uint32_t ip);
    void (*script_jump)(void*,uint32_t id,uint32_t ip);
    uint32_t (*variable)(void*,uint32_t offset,int32_t value);
    uint32_t (*frame)(void*,Re3GirlsFrame*);
    uint32_t (*car)(void*,const Re3GirlsToken*,Re3GirlsCar*);
    void (*scene)(void*,uint32_t operation,const Re3CharacterVector*);
    uint32_t (*ground)(void*,const Re3CharacterVector*,float ceiling,float* z);
    uint32_t (*models)(void*,const Re3GirlsModel*,uint32_t count,uint32_t load);
    uint32_t (*spawn)(void*,uint32_t index,const Re3GirlsModel*,const Re3CharacterVector*,float heading);
    void (*actor)(void*,uint32_t index,uint32_t operation);
    int32_t (*blip)(void*,int32_t actor,const Re3CharacterVector*,uint32_t colour,uint32_t scale);
    void (*clear_blip)(void*,int32_t);
    void (*message)(void*,const char*,uint32_t duration,uint32_t clear);
    void (*marker)(void*,const Re3GirlsMarker*);
} Re3GirlsHost;
typedef struct Re3GirlsService {
    uint32_t size,version;void* user;
    uint32_t (*command)(void*,const Re3GirlsScript*,const Re3GirlsHost*);
    void (*update)(void*,const Re3GirlsHost*);
    void (*clear)(void*,const Re3GirlsHost*);
    void (*draw)(void*,const Re3GirlsHost*);
} Re3GirlsService;
#endif
