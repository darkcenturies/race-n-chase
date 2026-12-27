#ifndef RE3_RADIO_SERVICE_H
#define RE3_RADIO_SERVICE_H
#include "MenuService.h"
/* Station IDs are saved/script values: 0..8 broadcasts,9 user tracks,10 police,
 * 11 off,12 campaign broadcast. Stream indices remain private to the host. */
typedef struct Re3RadioIcon {
 uint32_t size;int32_t station;uint32_t selected;
 float left,top,right,bottom;
} Re3RadioIcon;
typedef struct Re3RadioRow {uint32_t size,user_tracks,campaign_track;int32_t selected;float width,height,y,mouse_x,mouse_y;} Re3RadioRow;
typedef struct Re3RadioService {
 uint32_t size,version;void* user;
 int32_t (*next_station)(void*,int32_t current,int32_t delta,uint32_t user_tracks,uint32_t campaign_track);
 const uint16_t* (*station_name)(void*,int32_t station);
 const char* (*campaign_file)(void*);
 uint32_t (*draw_icon)(void*,const Re3MenuHost*,const Re3RadioIcon*);
 void (*renderer_release)(void*);
 uint32_t (*draw_row)(void*,const Re3MenuHost*,const Re3RadioRow*,int32_t* hovered_station);
} Re3RadioService;
#endif
