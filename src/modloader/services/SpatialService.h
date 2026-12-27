#ifndef RE3_SPATIAL_SERVICE_H
#define RE3_SPATIAL_SERVICE_H
#include <stdint.h>
enum Re3DistanceKind { RE3_DISTANCE_BUILDING_LOD,RE3_DISTANCE_VEHICLE_LOD,RE3_DISTANCE_PED_LOD,
    RE3_DISTANCE_VEHICLE_SPAWN,RE3_DISTANCE_PED_SPAWN,RE3_DISTANCE_SHADOW,RE3_DISTANCE_VEHICLE_VISIBLE,RE3_DISTANCE_PED_VISIBLE };
typedef struct Re3DistancePreferences {
    uint32_t size;
    float building_lod,vehicle_lod,ped_lod,vehicle_spawn,ped_spawn,shadow;
} Re3DistancePreferences;
enum Re3PopulationFlags { RE3_POP_PLAYER=1,RE3_POP_IN_VEHICLE=2,RE3_POP_SPECIAL=4,RE3_POP_UNUSED=8,
    RE3_POP_RANDOM=16,RE3_POP_MISSION=32,RE3_POP_PARKED=64,RE3_POP_LAW=128,RE3_POP_AMBULANCE=256,RE3_POP_FIRE=512 };
typedef struct Re3PopulationEntity {float x,y,z;uint32_t flags;} Re3PopulationEntity;
typedef void (*Re3PopulationConsumer)(void*,const Re3PopulationEntity*);
/* Engine-thread census. Enumerate emits copied facts for each live native pool
 * slot; it never filters population eligibility. The module owns classification,
 * near/far quotas and reserves. Neither side may retain callback arguments. */
typedef struct Re3PopulationWorld {
    uint32_t size;
    void* native_user;
    void (*enumerate)(void*,uint32_t,Re3PopulationConsumer,void*);
    float center_x,center_y,generation_multiplier,ped_creation_multiplier;
    int32_t random_cars,native_dispatch,native_parked,max_cars,max_peds,vehicle_free,ped_free;
    float zone_ped_density,zone_car_density,road_density,ped_density,ped_number_multiplier,car_number_multiplier;
} Re3PopulationWorld;
typedef struct Re3SpatialService {
    uint32_t size,version;
    void* user;
    void (*get_preferences)(void*,Re3DistancePreferences*);
    uint32_t (*set_preferences)(void*,const Re3DistancePreferences*);
    void (*load)(void*);
    void (*defaults)(void*,uint32_t);
    float (*distance)(void*,uint32_t,float);
    uint32_t (*population_allowed)(void*,const Re3PopulationWorld*,float,uint32_t,uint32_t);
    int32_t (*vehicle_count)(void*,const Re3PopulationWorld*,uint32_t);
    uint32_t (*distant_ped_band)(void*,float,float,float*,float*);
} Re3SpatialService;
#endif
