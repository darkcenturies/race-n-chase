#ifndef RE3_ANIMATION_SERVICE_H
#define RE3_ANIMATION_SERVICE_H
#include <stdint.h>
enum Re3OccupantFlags { RE3_OCCUPANT_CAR=1, RE3_OCCUPANT_LOW=2 };
enum Re3OccupantPose { RE3_OCCUPANT_NATIVE_DRIVER=0, RE3_OCCUPANT_PASSENGER=1, RE3_OCCUPANT_PASSENGER_LOW=2 };
enum Re3LookBackAction { RE3_LOOK_BACK_KEEP=0, RE3_LOOK_BACK_BEGIN=1, RE3_LOOK_BACK_RESUME=2 };
/* Engine-thread, synchronous reads of the already selected native descriptor.
 * read returns bytes copied, 0 at EOF. rewind returns 1 on success.
 * No descriptor is closed by a module. Result bytes belong to the module until
 * release(lease), reset or unload; do not free them using the host allocator. */
typedef struct Re3AnimationStream {
    uint32_t size;
    void* user;
    uint32_t (*read)(void*,uint8_t*,uint32_t capacity);
    uint32_t (*rewind)(void*);
} Re3AnimationStream;
typedef struct Re3AnimationResult { uint32_t size,count; const uint8_t* bytes; uint64_t lease; } Re3AnimationResult;
typedef struct Re3AnimationService {
    uint32_t size,version;
    void* user;
    uint32_t (*merge)(void*,const Re3AnimationStream*,Re3AnimationResult*);
    void (*release)(void*,uint64_t);
    uint32_t (*passenger)(void*,uint32_t facts);
    uint32_t (*look_back)(void*,uint32_t first_person,uint32_t looking_left,uint32_t association,float blend,float delta,float* resume_delta);
    void (*reset)(void*);
} Re3AnimationService;
#endif
