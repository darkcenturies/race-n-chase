#ifndef RE3_TUTORIAL_SERVICE_H
#define RE3_TUTORIAL_SERVICE_H
#include "CharacterService.h"
enum Re3TutorialFlags {RE3_TUT_PLAYER=1,RE3_TUT_ALIVE=2,RE3_TUT_VEHICLE=4,RE3_TUT_CUTSCENE=8,RE3_TUT_REPLAY=16,RE3_TUT_MISSION=32,RE3_TUT_SCRIPT=64,RE3_TUT_IDLE=128,RE3_TUT_FRENZY=256};
typedef struct Re3TutorialFrame {uint32_t size,flags,now,main_size,mission_flag,missions,controls,launcher_control;Re3CharacterVector position;float heading,health,armour,cars,peds;int32_t wanted,chaos,level,retry;uint32_t streaming,ignored,swat;} Re3TutorialFrame;
typedef struct Re3TutorialHost {
 uint32_t size;void* user;
 uint32_t (*frame)(void*,Re3TutorialFrame*);
 void (*pause)(void*,uint32_t);
 uint32_t (*mission)(void*,uint32_t index,uint8_t*,uint32_t capacity);
 int32_t (*global)(void*,uint32_t);
 void (*remove_pickup)(void*,int32_t);
 int32_t (*scene)(void*,const Re3CharacterVector*,int32_t restore_level);
 uint32_t (*ground)(void*,const Re3CharacterVector*,float ceiling,float*);
 void (*teleport)(void*,const Re3CharacterVector*,float heading,uint32_t clear_motion);
 uint64_t (*launch)(void*,const uint8_t*,uint32_t size,uint32_t index);
 uint32_t (*alive)(void*,uint64_t);
 void (*fail)(void*);
 void (*restore)(void*,const Re3TutorialFrame*,uint32_t player_values);
 void (*close_trainer)(void*);
 void (*sound)(void*,uint32_t passed);
 void (*preview)(void*,uint32_t elapsed,uint32_t passed,int32_t time_limit,int32_t kills,const char* text,const char* passed_text);
} Re3TutorialHost;
typedef struct Re3TutorialService {
 uint32_t size,version;void* user;
 uint32_t (*start)(void*,const Re3TutorialHost*,int32_t kind,uint32_t native_launcher);
 uint32_t (*active)(void*);
 void (*cancel)(void*,const Re3TutorialHost*);
 void (*update)(void*,const Re3TutorialHost*);
 void (*reset)(void*);
 uint32_t (*preview_start)(void*,const Re3TutorialHost*);
 uint32_t (*preview_active)(void*);
 void (*preview_stop)(void*);
 void (*preview_draw)(void*,const Re3TutorialHost*);
} Re3TutorialService;
#endif
