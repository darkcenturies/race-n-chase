#ifndef RE3_WORLD_SERVICE_H
#define RE3_WORLD_SERVICE_H
#include <stdint.h>
/* Engine-thread only. Tokens identify borrowed native objects; a module must
 * never dereference them. The host validates generation and object identity.
 * Callback tables are copied; their code and user context outlive game shutdown.
 * All coordinates are world units, time is wrapping milliseconds. */
enum Re3WorldKind { RE3_WORLD_CAMERA=0, RE3_WORLD_LAND_MINE=1, RE3_WORLD_SEA_MINE=2 };
enum Re3WorldFlags { RE3_WORLD_AVAILABLE=1, RE3_WORLD_CAR=2, RE3_WORLD_BOAT=4, RE3_WORLD_CAMERA_ACTIVE=8 };
typedef struct Re3WorldPoint { float x,y,z; } Re3WorldPoint;
typedef struct Re3WorldFrame {
    uint32_t size,flags,now;
    Re3WorldPoint player;
    uint64_t vehicle,camera_vehicle;
} Re3WorldFrame;
typedef struct Re3WorldHost {
    uint32_t size;
    void* user;
    /* 0: no longer owned, 1: active, 2: collected/removed but owned. */
    uint32_t (*query)(void*,int32_t,uint64_t);
    uint32_t (*spawn)(void*,uint32_t,const Re3WorldPoint*,int32_t*,uint64_t*);
    void (*remove)(void*,int32_t,uint64_t);
    uint32_t (*water)(void*,const Re3WorldPoint*,uint32_t,float*);
    uint32_t (*ground)(void*,const Re3WorldPoint*,float*);
    uint32_t (*vertical)(void*,const Re3WorldPoint*,float,float*,float*);
    uint32_t (*camera_active)(void*);
    void (*restore_camera)(void*);
    void (*clear_camera)(void*);
} Re3WorldHost;
typedef struct Re3WorldService {
    uint32_t size,version;
    void* user;
    void (*update)(void*,const Re3WorldFrame*,const Re3WorldHost*);
    void (*clear)(void*);
    void (*reset)(void*);
    uint32_t (*location)(void*,int32_t,Re3WorldPoint*);
    void (*own_control)(void*,uint32_t);
    void (*yield_camera)(void*);
    void (*collected)(void*,uint64_t);
} Re3WorldService;
#endif
