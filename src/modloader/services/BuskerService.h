#ifndef RE3_BUSKER_SERVICE_H
#define RE3_BUSKER_SERVICE_H
#include <stdint.h>
#include "CharacterService.h"
enum Re3BuskerFlags { RE3_BUSKER_AVAILABLE=1,RE3_BUSKER_IN_VEHICLE=2,RE3_BUSKER_STANDING=4 };
enum Re3BuskerActorFlags { RE3_BUSKER_PRESENT=1,RE3_BUSKER_ALIVE=2,RE3_BUSKER_IDLE=4 };
typedef struct Re3BuskerActor {uint32_t flags;float health;Re3CharacterVector position;} Re3BuskerActor;
typedef struct Re3BuskerFrame {uint32_t size,flags,now;int32_t money;Re3CharacterVector player;Re3BuskerActor actors[4];} Re3BuskerFrame;
typedef struct Re3BuskerGround {uint32_t found,water;int32_t model,surface;float z,normal_z,water_z;} Re3BuskerGround;
typedef struct Re3BuskerAsset {char model[1024],texture[1024];} Re3BuskerAsset;
typedef struct Re3BuskerMarker {uint32_t id;Re3CharacterVector position;float radius;uint8_t r,g,b,a;uint16_t period;float pulse;} Re3BuskerMarker;
enum Re3BuskerActorAction {RE3_BUSKER_REMOVE=0,RE3_BUSKER_HOLD=1,RE3_BUSKER_GRAVITY=2};
enum Re3BuskerSoundAction {RE3_BUSKER_SOUND_UPDATE=0,RE3_BUSKER_SOUND_THANKS=1,RE3_BUSKER_SOUND_STOP=2,RE3_BUSKER_SOUND_RESET=3};
/* Callbacks are synchronous and engine-thread only. Actor indices address the
 * host's four private, generation-checked pool references, never native pointers. */
typedef struct Re3BuskerHost {
    uint32_t size;void* user;
    uint32_t (*assets)(void*,const Re3BuskerAsset*,uint32_t);
    uint32_t (*ground)(void*,const Re3CharacterVector*,float,float,Re3BuskerGround*);
    uint32_t (*blocked)(void*,const Re3CharacterVector*,float);
    uint32_t (*spawn)(void*,uint32_t,const Re3CharacterVector*,float,uint32_t,float,Re3BuskerActor*);
    void (*actor)(void*,uint32_t,uint32_t,const Re3CharacterVector*);
    uint32_t (*gesture)(void*,uint32_t,float,float,float);
    uint32_t (*charge)(void*,uint32_t);
    void (*help)(void*,const char*,uint32_t);
    void (*marker)(void*,const Re3BuskerMarker*);
    void (*sound)(void*,uint32_t,uint32_t,const Re3CharacterVector*);
} Re3BuskerHost;
typedef struct Re3BuskerAudioAssets {char song[128],voice[1024];uint32_t loops;} Re3BuskerAudioAssets;
typedef struct Re3BuskerAudioFrame {
    uint32_t size,audible,voice_playing;double now,duration;float step,music,sfx;
    Re3CharacterVector camera,right,forward,origin,voice;
} Re3BuskerAudioFrame;
typedef struct Re3BuskerAudioMix {float song_gain,voice_gain,left_x,right_x,song_z,voice_x,voice_z;} Re3BuskerAudioMix;
typedef struct Re3BuskerJoint {char name[32];Re3CharacterMatrix bind;} Re3BuskerJoint;
typedef struct Re3BuskerService {
    uint32_t size,version;void* user;
    void (*update)(void*,const Re3BuskerFrame*,const Re3BuskerHost*);
    void (*clear)(void*,const Re3BuskerHost*,uint32_t reset);
    uint32_t (*pose)(void*,uint32_t,double,const Re3BuskerJoint*,Re3CharacterMatrix*,uint32_t);
    uint32_t (*location)(void*,uint32_t arrival,Re3CharacterVector*);
    uint32_t (*audio_assets)(void*,Re3BuskerAudioAssets*);
    uint32_t (*audio_mix)(void*,const Re3BuskerAudioFrame*,Re3BuskerAudioMix*);
    void (*audio_stop)(void*,double now,uint32_t reset);
    uint32_t (*enabled)(void*);
    void (*configure)(void*,uint32_t);
} Re3BuskerService;
#endif
