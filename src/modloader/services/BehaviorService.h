#ifndef RE3_BEHAVIOR_SERVICE_H
#define RE3_BEHAVIOR_SERVICE_H
#include <stdint.h>
#include <stddef.h>
enum Re3ParticleObjectKind { RE3_PARTICLE_OBJECT_OTHER=0,RE3_PARTICLE_OBJECT_FULL_RATE=1,
    RE3_PARTICLE_OBJECT_WATER_SPLASH=2,RE3_PARTICLE_OBJECT_AROUND=3 };
/* Semantic identifiers, not the engine's enum domain. The host supplies the
 * actual indices from its pinned sample headers. All output arrays are copied.
 * Order: rev1..8, Cessna idle; Chevy/BMW/bus/bus2/Jeep/pickup/Porsche/truck
 * horns; ambulance/alarm/ice-cream/police sirens. Banks: none/Pacard/Pathfinder/
 * Spider/Merc/truck/hotrod. No native enum value is embedded in a mod. */
typedef struct Re3BehaviorAudioIds {
    uint32_t size;
    int32_t samples[21],banks[7];
} Re3BehaviorAudioIds;
typedef struct Re3BehaviorService {
    uint32_t size,version;
    void* user;
    uint32_t (*custom_particles)(void*);
    uint32_t (*vehicle_sound)(void*,int32_t,const Re3BehaviorAudioIds*,int32_t*,uint32_t);
    uint32_t (*sound_count)(void*);
    uint32_t (*particle_skip)(void*,uint32_t,uint32_t);
    uint32_t (*particle_cycles)(void*,uint32_t,uint32_t);
    uint32_t (*boat_propeller_splash)(void*);
} Re3BehaviorService;
#define RE3_BEHAVIOR_BYTES_THROUGH(member) (offsetof(Re3BehaviorService,member)+sizeof(((Re3BehaviorService*)0)->member))
#endif
