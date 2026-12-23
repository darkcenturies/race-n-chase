#ifndef RE3_MISSION_FLOW_SERVICE_H
#define RE3_MISSION_FLOW_SERVICE_H
#include <stdint.h>
#include "DarkelMissionService.h"
enum Re3MissionFlowFlags {RE3_MF_SUPPORTED=1,RE3_MF_PLAYER=2,RE3_MF_PLAYING=4,RE3_MF_RESTART=8,RE3_MF_LOAD=16,RE3_MF_CONTROLLED=32};
typedef struct Re3MissionFlowFrame {uint32_t size,flags,now,on_mission_offset,hour;Re3DarkelPoint player;float heading,foot_offset;int32_t icon_opening,icon_weapon,icon_darkel,icon_el,icon_ice;} Re3MissionFlowFrame;
enum Re3MissionFlowAction {RE3_MF_RESTART_GAME=1,RE3_MF_RESTORE_CONTROL=2,RE3_MF_CLEAR_MISSION=3,RE3_MF_CLOSE_TRAINER=4};
typedef struct Re3MissionFlowHost {
 uint32_t size,version;void* user;
 uint32_t (*frame)(void*,Re3MissionFlowFrame*);
 uint32_t (*global)(void*,uint32_t offset,int32_t*);
 uint32_t (*thread_alive)(void*,uint64_t);
 uint32_t (*thread_start)(void*,uint32_t root);
 void (*thread_wake)(void*,uint64_t,uint32_t time);
 uint32_t (*object_exists)(void*,int32_t handle);
 uint32_t (*blip_exists)(void*,int32_t handle);
 int32_t (*resolve_model)(void*,int32_t model);
 uint32_t (*load_model)(void*,int32_t model);
 uint64_t (*vm_begin)(void*);
 uint32_t (*vm_execute)(void*,uint64_t,const uint8_t*,uint32_t);
 void (*vm_end)(void*,uint64_t);
 void (*pause)(void*,uint32_t);
 void (*action)(void*,uint32_t);
 void (*teleport)(void*,const Re3DarkelPoint*,float heading,uint32_t clear_motion);
 void (*load_scene)(void*,const Re3DarkelPoint*);
 uint32_t (*vertical)(void*,const Re3DarkelPoint* top,float bottom,Re3DarkelPoint* hit,float* normal_z);
 uint32_t (*clear_sphere)(void*,const Re3DarkelPoint*,float radius);
 uint32_t (*pickup)(void*,int32_t handle,Re3DarkelPoint*);
 uint32_t (*activity_vehicle)(void*,int32_t model,int32_t existing_handle,const Re3DarkelPoint* near,const Re3DarkelPlacement*,Re3DarkelPoint* beside);
 void (*clock)(void*,uint32_t hour);
 const char* (*translate)(void*,const char* key);
 void (*log)(void*,const char*);
 uint32_t (*darkel_count)(void*);
 int32_t (*darkel_job)(void*,int32_t position);
 const char* (*darkel_name)(void*,int32_t job);
 uint32_t (*darkel_completed)(void*,int32_t job);
 void (*darkel_checkpoint)(void*,int32_t position);
 uint32_t (*darkel_locate)(void*);
 const char* (*darkel_status)(void*);
 void (*reload_timecycle)(void*);
 void (*rain)(void*,float);
} Re3MissionFlowHost;
enum Re3MissionNodeFlags {RE3_MN_DONE=1,RE3_MN_AVAILABLE=2,RE3_MN_SELECTED=4,RE3_MN_REPEATABLE=8,RE3_MN_OPENING=16,RE3_MN_BOOT=32,RE3_MN_ALTERNATIVES=64};
/* Query output strings are borrowed until the next node()/translate() query.
 * Consumers copy them before fetching the next row. No native objects cross. */
typedef struct Re3MissionNode {uint32_t size,flags;int32_t index,category,icon,depth,activity,weapon,quota,vehicle;const char* title;const char* script;} Re3MissionNode;
typedef struct Re3MissionEdge {int32_t parent;uint32_t optional;} Re3MissionEdge;
typedef struct Re3MissionFlowService {
 uint32_t size,version;void* user;
 uint32_t (*read)(void*,const Re3MissionFlowHost*,const uint8_t*,uint32_t bytes);
 void (*thread)(void*,uint64_t identity,uint32_t root);
 uint32_t (*skip_launch)(void*,int32_t mission);
 uint32_t (*select)(void*,const Re3MissionFlowHost*,int32_t index,uint32_t travel);
 void (*update)(void*,const Re3MissionFlowHost*);
 void (*after_frontend)(void*,const Re3MissionFlowHost*);
 const char* (*status)(void*);
 uint32_t (*busy)(void*);
 uint32_t (*count)(void*,const Re3MissionFlowHost*);
 uint32_t (*node)(void*,const Re3MissionFlowHost*,int32_t index,Re3MissionNode*);
 uint32_t (*edges)(void*,int32_t index,Re3MissionEdge*,uint32_t capacity);
 uint32_t (*prerequisites)(void*,int32_t index,int32_t*,uint32_t capacity);
} Re3MissionFlowService;
#endif
