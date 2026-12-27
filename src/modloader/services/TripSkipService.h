#ifndef RE3_TRIP_SKIP_SERVICE_H
#define RE3_TRIP_SKIP_SERVICE_H
#include <stdint.h>
#include "DarkelService.h"
#include "MenuService.h"
enum Re3TripFlags {RE3_TRIP_PLAYER=1,RE3_TRIP_DEAD=2,RE3_TRIP_CUTSCENE=4,RE3_TRIP_REPLAY=8,RE3_TRIP_PHOTO=16,RE3_TRIP_LOCKED=32,RE3_TRIP_VEHICLE=64,RE3_TRIP_DRIVER=128,RE3_TRIP_MENU=256,RE3_TRIP_PAUSED=512,RE3_TRIP_MISSION=1024,RE3_TRIP_KEY=2048,RE3_TRIP_WAYPOINT=4096};
typedef struct Re3TripFrame {uint32_t size,flags,now,script_size,script_hash,mission_count,passed;int32_t model,waypoint_slot;uint64_t player,vehicle;Re3DarkelPoint position,forward,waypoint;float foot_offset,width,height;char mission[9],world[64];} Re3TripFrame;
enum Re3TripBlipFlags {RE3_TRIP_BLIP_ACTIVE=1,RE3_TRIP_BLIP_COORD=2,RE3_TRIP_BLIP_NO_SPRITE=4,RE3_TRIP_BLIP_RADAR=8};
typedef struct Re3TripBlip {int32_t slot;uint32_t flags;Re3DarkelPoint position;} Re3TripBlip;
typedef struct Re3TripHost {
 uint32_t size,version;void* user;
 uint32_t (*frame)(void*,Re3TripFrame*);
 uint32_t (*blips)(void*,Re3TripBlip*,uint32_t capacity);
 uint64_t (*scene_begin)(void*,const Re3DarkelPoint*);
 void (*scene_end)(void*,uint64_t,uint32_t restore);
 uint32_t (*vertical)(void*,const Re3DarkelPoint*,float bottom,Re3DarkelPoint*,float* normal,float* water);
 uint32_t (*move)(void*,uint64_t,const Re3DarkelPoint*,float heading,float fade);
 void (*text)(void*,const Re3MenuText*,uint32_t shadow,Re3MenuColour);
} Re3TripHost;
typedef struct Re3TripSkipService {
 uint32_t size,version;void* user;
 void (*update)(void*,const Re3TripHost*);
 void (*reset)(void*);
 void (*draw)(void*,const Re3TripHost*);
 uint32_t (*request)(void*,const Re3TripHost*,uint32_t mission);
 uint32_t (*available)(void*,const Re3TripHost*);
 const char* (*status)(void*);
} Re3TripSkipService;
#endif
