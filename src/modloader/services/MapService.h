#ifndef RE3_MAP_SERVICE_H
#define RE3_MAP_SERVICE_H
#include "MenuService.h"
/* Engine-thread snapshots. Icon IDs are the pinned III RadarSprites order
 * 1..21, not model or texture handles. World/zone data and labels are borrowed
 * for the call. Native code retains radar textures, clipping and streaming. */
typedef struct Re3MapPickup {float x,y;uint32_t package,rampage;} Re3MapPickup;
typedef struct Re3MapFrame {
 uint32_t size;Re3MenuFrame menu;float origin_x,content_width;
 float centre_x,centre_y,half_size,player_x,player_y;
 uint32_t input_enabled,show_mouse,alpha,packages,total_packages,jumps,total_jumps;
 uint32_t pickup_count;const Re3MapPickup* pickups;
} Re3MapFrame;
typedef struct Re3MapInput {
 uint32_t size,toggle_legend,set_waypoint,drag,left,right,up,down,wheel_up,wheel_down,zoom_in,zoom_out;
 float stick_x,stick_y;
} Re3MapInput;
typedef struct Re3MapView {
 uint32_t size;float left,top,right,bottom,centre_x,centre_y,half_size,pointer_x,pointer_y;
 uint32_t pointer_inside,waypoint;float world_x,world_y;
} Re3MapView;
typedef struct Re3MapHost {
 uint32_t size,version;void* user;const Re3MenuHost* canvas;
 uint32_t (*icon)(void*,uint32_t id,const Re3MenuQuad*);
} Re3MapHost;
enum Re3MapSetting {RE3_MAP_LEGEND=0,RE3_MAP_COLLECTIBLES=1};
typedef struct Re3MapService {
 uint32_t size,version;void* user;
 uint32_t (*update)(void*,const Re3MapFrame*,const Re3MapInput*,Re3MapView*);
 void (*record_icon)(void*,uint32_t,float,float);
 void (*record_objective)(void*,float,float,uint32_t rgba);
 void (*annotations)(void*,const Re3MapHost*,const Re3MapFrame*,const Re3MapView*);
 void (*chrome)(void*,const Re3MapHost*,const Re3MapFrame*,const Re3MapView*,const uint16_t* zone);
 int32_t (*setting)(void*,uint32_t);
 uint32_t (*set_setting)(void*,uint32_t,int32_t);
} Re3MapService;
#endif
