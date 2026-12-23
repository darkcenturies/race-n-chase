#ifndef RE3_POLICE_SERVICE_H
#define RE3_POLICE_SERVICE_H
#include "MenuService.h"
enum Re3PoliceFlags {RE3_POLICE_CAR=1,RE3_POLICE_LAW=2,RE3_POLICE_PLAYER=4,RE3_POLICE_WRECKED=8,RE3_POLICE_SCRIPTED=16};
/* Kind0 patrol,1 FBI,2 SWAT,3 army truck,4 tank. Copied radar-space facts. */
typedef struct Re3PoliceVehicle {uint32_t flags,kind;float health,x,y,angle;} Re3PoliceVehicle;
typedef struct Re3PoliceFrame {
 uint32_t size,map,count;const Re3PoliceVehicle* vehicles;
 float cx,cy,xx,xy,yx,yy,size_x,size_y;
} Re3PoliceFrame;
typedef struct Re3PoliceHost {uint32_t size,version;void* user;const Re3MenuHost* canvas;uint64_t (*patrol_image)(void*,Re3MenuImage*);} Re3PoliceHost;
typedef struct Re3PoliceService {
 uint32_t size,version;void* user;
 void (*draw)(void*,const Re3PoliceHost*,const Re3PoliceFrame*);
 void (*release)(void*);
} Re3PoliceService;
#endif
