#ifndef RE3_VEHICLE_SHAPE_SERVICE_H
#define RE3_VEHICLE_SHAPE_SERVICE_H
#include <stdint.h>
/* Copied car-local values only. Calls are synchronous on the engine thread.
 * Native geometry, materials, atomics and original mesh references stay in the
 * adapter. No pointer in this table may be retained by the module. */
typedef struct Re3ShapeVector { float x,y,z; } Re3ShapeVector;
typedef struct Re3ShapeImpact {
    Re3ShapeVector point,inward,centre;
    float radius,depth,height_radius,half_length,half_width,severity,frontal;
} Re3ShapeImpact;
enum Re3ShapeContactFlags {
    RE3_SHAPE_ROAD_CAR=1, RE3_SHAPE_DAMAGE_ALLOWED=2,
    RE3_SHAPE_PLAYER_ONLY=4, RE3_SHAPE_PLAYER_CAUSED=8,
    RE3_SHAPE_BUILDING=16
};
typedef struct Re3ShapeContact {
    uint32_t size,flags;
    int32_t model_id;
    Re3ShapeVector point,normal,centre,half_size;
    float impulse,mass,normal_up;
} Re3ShapeContact;
typedef struct Re3VehicleShapeService {
    uint32_t size,version;
    void* user;
    uint32_t (*enabled)(void*);
    void (*configure)(void*,uint32_t enabled);
    uint32_t (*contact)(void*,const Re3ShapeContact*,Re3ShapeImpact*);
    uint32_t (*part)(void*,const char* ancestry_names);
    uint32_t (*displace)(void*,const Re3ShapeImpact*,const Re3ShapeVector* original,
                         const Re3ShapeVector* current,Re3ShapeVector* result,uint32_t count);
    uint32_t (*detach_wheel)(void*,float impulse,float multiplier,uint32_t other_vehicle,float other_impulse);
} Re3VehicleShapeService;
#endif
