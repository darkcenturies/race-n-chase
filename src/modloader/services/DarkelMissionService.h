#ifndef RE3_DARKEL_MISSION_SERVICE_H
#define RE3_DARKEL_MISSION_SERVICE_H
#include "DarkelService.h"
enum Re3DarkelFrameFlags {
 RE3_DM_SUPPORTED=1,RE3_DM_MISSION=2,RE3_DM_SCRIPT=4,RE3_DM_FRENZY=8,
 RE3_DM_REPLAY=16,RE3_DM_CUTSCENE=32,RE3_DM_CONTROLS=64,RE3_DM_PLAYING=128,
 RE3_DM_PAUSED=256,RE3_DM_TRAINER=512,RE3_DM_ACTION=1024,RE3_DM_HORN=2048
};
enum Re3DarkelCarFlags {RE3_DM_WRECKED=1,RE3_DM_SIREN=2};
typedef struct Re3DarkelCar {Re3DarkelToken token;Re3DarkelPoint position;float speed,health;uint32_t flags;} Re3DarkelCar;
typedef struct Re3DarkelMissionFrame {
 uint32_t size,now,flags;Re3DarkelPed player;Re3DarkelToken vehicle;
 int32_t wanted,free_peds,free_cars,free_blips;uint32_t frenzy_passed;
} Re3DarkelMissionFrame;
enum Re3DarkelModelRole {RE3_DM_BUSINESSMAN1=0,RE3_DM_BUSINESSMAN2,RE3_DM_BUSINESSMAN3,RE3_DM_ICECREAM,RE3_DM_COMPACT,RE3_DM_FBICAR,RE3_DM_TANK,RE3_DM_ROCKET,RE3_DM_GRENADE};
enum Re3DarkelMessageAction {RE3_DM_CLEAR_MESSAGE=0,RE3_DM_MESSAGE=1,RE3_DM_BIG_MESSAGE=2,RE3_DM_RESULT=3};
enum Re3DarkelSound {RE3_DM_SOUND_START=0,RE3_DM_SOUND_PASS=1,RE3_DM_SOUND_FAIL=2};
enum Re3DarkelPlayerAction {RE3_DM_GIVE_GRENADE=0,RE3_DM_WANTED=1,RE3_DM_TELEPORT=2,RE3_DM_CLOSE_TRAINER=3};
enum Re3DarkelPlacementFlags {RE3_DM_AMBIENT_CAR=1,RE3_DM_BULLET_PROOF=2,RE3_DM_FIRE_PROOF=4,RE3_DM_FIXED_COLOUR=8,RE3_DM_NEAREST_ROAD=16};
typedef struct Re3DarkelPlacement {
 float ground_up,ground_down,floor_drift,normal_min;
 float spiral_radius;uint32_t spiral_trials;
 float column_step,column_radius,normal_footprint,max_floor_difference;
 uint32_t flags;uint8_t colour1,colour2;float road_search,road_max_distance;
} Re3DarkelPlacement;
typedef struct Re3DarkelMarker {uint32_t id;Re3DarkelPoint position;float size;uint8_t r,g,b,a;uint32_t period;float pulse;} Re3DarkelMarker;
typedef struct Re3DarkelMissionHost {
 uint32_t size,version;void* user;
 uint32_t (*frame)(void*,Re3DarkelMissionFrame*);
 uint32_t (*ped)(void*,const Re3DarkelToken*,Re3DarkelPed*);
 uint32_t (*car)(void*,const Re3DarkelToken*,Re3DarkelCar*);
 uint32_t (*surface)(void*,const Re3DarkelPoint*,float up,float down,Re3DarkelPoint*,float* normal_z,float* water);
 uint32_t (*sphere_clear)(void*,const Re3DarkelPoint*,float radius,uint32_t include_movable);
 uint32_t (*line_of_sight)(void*,const Re3DarkelPoint*,const Re3DarkelPoint*);
 uint32_t (*road)(void*,const Re3DarkelPoint*,float search,Re3DarkelPoint*);
 void (*load_scene)(void*,const Re3DarkelPoint*);
 int32_t (*model)(void*,uint32_t role);
 uint32_t (*load_model)(void*,int32_t);
 uint32_t (*spawn_ped)(void*,int32_t,const Re3DarkelPoint*,const Re3DarkelPoint* walk_to,Re3DarkelToken*);
 uint32_t (*spawn_car)(void*,int32_t,const Re3DarkelPoint*,const Re3DarkelPlacement*,Re3DarkelToken*);
 void (*remove)(void*,const Re3DarkelToken*);
 void (*blow_up)(void*,const Re3DarkelToken*,const Re3DarkelToken*);
 int32_t (*blip)(void*,const Re3DarkelToken*,const Re3DarkelPoint*,uint32_t contact);
 void (*clear_blip)(void*,int32_t);
 void (*marker)(void*,const Re3DarkelMarker*);
 uint64_t (*take_inventory)(void*);
 void (*restore_inventory)(void*,uint64_t);
 uint32_t (*mission_flag)(void*,uint32_t acquire);
 void (*message)(void*,uint32_t action,const char*,uint32_t duration,int32_t style);
 void (*sound)(void*,uint32_t);
 void (*player_action)(void*,uint32_t,int32_t,const Re3DarkelPoint*);
 void (*frenzy)(void*,uint32_t start,uint32_t duration,uint32_t count,const int32_t* models,uint32_t models_count);
 /* An optional independent scene capability. Missing authored scene assets
  * retain the original two-step text briefing. These callbacks never transfer
  * ownership of a native cutscene actor/camera/audio object. */
 uint32_t (*scene_available)(void*,int32_t job);
 uint32_t (*scene_start)(void*,int32_t job,const Re3DarkelPoint* floor);
 uint32_t (*scene_state)(void*); /* 0 inactive, 1 running, 2 finished */
 void (*scene_stop)(void*);
 void (*reward)(void*,int32_t job);
} Re3DarkelMissionHost;
typedef struct Re3DarkelMissionStatus {
 uint32_t size,completed,active,marker_ready;int32_t job,phase,score,next_job;
 uint32_t timer_active,seconds,counter_active;int32_t counter;
 Re3DarkelPoint destination,meeting;
} Re3DarkelMissionStatus;
/* Copied IDE-style definition. The host validates the pinned model/type/stats
 * and animation domains before calling its native ped-model loader. */
typedef struct Re3DarkelPedModel {
 uint32_t size;int32_t model;
 char name[24],texture[24],ped_type[24],stats[24],animation[24];
 uint32_t cars;
} Re3DarkelPedModel;
typedef struct Re3DarkelMissionService {
 uint32_t size,version;void* user;
 void (*update)(void*,const Re3DarkelMissionHost*);
 uint32_t (*start)(void*,const Re3DarkelMissionHost*,int32_t job);
 void (*interact)(void*,const Re3DarkelMissionHost*);
 uint32_t (*locate)(void*,const Re3DarkelMissionHost*);
 void (*cancel)(void*,const Re3DarkelMissionHost*);
 void (*clear)(void*,const Re3DarkelMissionHost*);
 void (*reset)(void*,const Re3DarkelMissionHost*);
 void (*killed)(void*,const Re3DarkelToken*,uint32_t explosion,uint32_t replay);
 void (*destroyed)(void*,const Re3DarkelToken*,uint32_t player_culprit,uint32_t replay);
 void (*status)(void*,const Re3DarkelMissionHost*,Re3DarkelMissionStatus*);
 const char* (*text)(void*);
 const char* (*job_name)(void*,int32_t);
 int32_t (*flow_job)(void*,int32_t position);
 void (*checkpoint)(void*,const Re3DarkelMissionHost*,int32_t);
 void (*load_completed)(void*,uint32_t mask);
 uint32_t (*cache_position)(void*,const Re3DarkelMissionHost*,int32_t,Re3DarkelPoint*);
 uint32_t (*travel_cache)(void*,const Re3DarkelMissionHost*,int32_t);
 uint32_t (*contact_model)(void*,Re3DarkelPedModel*);
} Re3DarkelMissionService;
#endif
