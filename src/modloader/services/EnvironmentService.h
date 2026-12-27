#ifndef RE3_ENVIRONMENT_SERVICE_H
#define RE3_ENVIRONMENT_SERVICE_H
#include <stdint.h>
/* Values only, engine thread. World queries are borrowed synchronous callbacks;
 * modules retain no native corona, camera, particle or renderer objects. */
enum Re3SightMask { RE3_SIGHT_BUILDINGS=1, RE3_SIGHT_VEHICLES=2, RE3_SIGHT_PEDS=4,
    RE3_SIGHT_OBJECTS=8, RE3_SIGHT_DUMMIES=16, RE3_SIGHT_SEE_THROUGH=32, RE3_SIGHT_CAMERA=64 };
typedef struct Re3EnvironmentPoint { float x,y,z; } Re3EnvironmentPoint;
typedef uint32_t (*Re3EnvironmentSight)(void*,const Re3EnvironmentPoint*,const Re3EnvironmentPoint*,uint32_t mask);
typedef struct Re3RoadFrame { uint32_t size; float rain,extra,wetness,width,length,brightness; } Re3RoadFrame;
typedef struct Re3CoronaFacts {
    uint32_t size,on_screen,sun,cloud_blocked,fade_alpha;
    float height;
    Re3EnvironmentPoint light,eye;
} Re3CoronaFacts;
typedef struct Re3SmokeProfile {
    uint32_t size;
    int32_t alpha,fade_time,fade_amount,life;
    float expansion;
} Re3SmokeProfile;
typedef struct Re3SmokeParticle {
    uint32_t size;
    float scale,expansion,velocity_z;
    int32_t alpha,rotation;
} Re3SmokeParticle;
typedef struct Re3EnvironmentService {
    uint32_t size,version;
    void* user;
    float (*horizon_clip)(void*,float,uint32_t record_detail);
    float (*detail_scan)(void*,float,float);
    float (*lod_distance)(void*,float,float);
    int32_t (*island_loading)(void*,int32_t);
    int32_t (*horizon_mode)(void*);
    uint32_t (*set_horizon)(void*,int32_t);
    void (*road_frame)(void*,float hour,float rain,Re3RoadFrame*);
    float (*road_brightness)(void*,const Re3RoadFrame*,const Re3CoronaFacts*,Re3EnvironmentSight,void*);
    uint32_t (*flare_visible)(void*,const Re3CoronaFacts*,Re3EnvironmentSight,void*);
    void (*adapt_smoke)(void*,Re3SmokeProfile*,Re3SmokeProfile*);
    uint32_t (*prepare_smoke)(void*,const Re3SmokeProfile*,uint32_t now,Re3SmokeParticle*);
    void (*reset)(void*);
    /* Optional built-in HorizonLogic mode. A negative value keeps lod_distance
       on the gameplay thread. Readers must check size before using this field. */
    int32_t (*published_lod_mode)(void*);
} Re3EnvironmentService;
#endif
