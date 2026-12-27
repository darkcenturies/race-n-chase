#ifndef RE3_DARKEL_SCENE_SERVICE_H
#define RE3_DARKEL_SCENE_SERVICE_H
#include "DarkelService.h"
#include "CharacterService.h"
#include "MenuService.h"
enum Re3DarkelSceneFlags {RE3_DS_RUNNING=1,RE3_DS_LOADED=2,RE3_DS_PROCESSING=4,RE3_DS_FINISHED=8,RE3_DS_PAUSED=16,RE3_DS_MENU=32,RE3_DS_SUBTITLES=64};
typedef struct Re3DarkelSceneFrame {uint32_t size,time,flags;float gain,width,height;Re3CharacterVector camera,right,forward;} Re3DarkelSceneFrame;
typedef struct Re3DarkelSceneRequest {uint32_t size;const char* name;int32_t contact_model;const char* contact_name;const char* contact_animation;const char* player_animation;Re3DarkelPoint floor;} Re3DarkelSceneRequest;
typedef struct Re3DarkelSoundState {uint32_t size,playing,paused;float seconds;} Re3DarkelSoundState;
enum Re3DarkelSoundCommand {RE3_DS_PLAY=1,RE3_DS_PAUSE=2,RE3_DS_SEEK=3,RE3_DS_GAIN=4,RE3_DS_POSITION=5,RE3_DS_REWIND=6};
typedef struct Re3DarkelSceneHost {
 uint32_t size,version;void* user;const Re3MenuHost* canvas;
 uint32_t (*frame)(void*,Re3DarkelSceneFrame*);
 uint64_t (*begin)(void*,const Re3DarkelSceneRequest*);
 void (*end)(void*,uint64_t);
 uint64_t (*sound_create)(void*,const int16_t* pcm,uint32_t samples,uint32_t rate);
 void (*sound_close)(void*,uint64_t);
 uint32_t (*sound_state)(void*,uint64_t,Re3DarkelSoundState*);
 void (*sound_command)(void*,uint64_t,uint32_t,float x,float y,float z);
 uint64_t (*model_open)(void*,const char* dff,const char* txd);
 void (*model_close)(void*,uint64_t);
 void (*text)(void*,const Re3MenuText*,uint32_t shadow,Re3MenuColour shadow_colour);
} Re3DarkelSceneHost;
typedef struct Re3DarkelHeadFrame {uint32_t size,time;Re3CharacterMatrix head;Re3CharacterVector target,left_shoulder,right_shoulder;} Re3DarkelHeadFrame;
typedef struct Re3DarkelArmFrame {uint32_t size,time;Re3CharacterMatrix arm[3];Re3CharacterVector left_shoulder,palm_local;} Re3DarkelArmFrame;
typedef struct Re3DarkelArmResult {uint32_t size;Re3CharacterMatrix arm[3],cane;uint64_t model;} Re3DarkelArmResult;
typedef struct Re3DarkelSceneService {
 uint32_t size,version;void* user;
 uint32_t (*available)(void*,int32_t job);
 uint32_t (*start)(void*,const Re3DarkelSceneHost*,int32_t job,const Re3DarkelPoint*);
 uint32_t (*active)(void*);
 uint32_t (*state)(void*,const Re3DarkelSceneHost*);
 uint32_t (*duration)(void*);
 const char* (*file)(void*,const char* requested);
 void (*stop)(void*,const Re3DarkelSceneHost*);
 void (*audio)(void*,const Re3DarkelSceneHost*);
 void (*draw)(void*,const Re3DarkelSceneHost*);
 uint32_t (*head)(void*,const Re3DarkelHeadFrame*,Re3CharacterMatrix*);
 uint32_t (*arm)(void*,const Re3DarkelArmFrame*,Re3DarkelArmResult*);
} Re3DarkelSceneService;
#endif
