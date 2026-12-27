#ifndef RE3_SHADOW_SERVICE_H
#define RE3_SHADOW_SERVICE_H
#include <stdint.h>
/* Geometry is a borrowed copy of the evaluated native world-space mesh.
 * Entity IDs include the native pool generation. Geometry revisions are opaque
 * serials, never native pointers. All callbacks run on the engine thread. */
typedef struct Re3ShadowPoint {float x,y,z;} Re3ShadowPoint;
typedef struct Re3ShadowTriangle {uint16_t a,b,c;} Re3ShadowTriangle;
typedef struct Re3ShadowMesh {uint32_t size,point_count,triangle_count;const Re3ShadowPoint* points;const Re3ShadowTriangle* triangles;} Re3ShadowMesh;
typedef void (*Re3ShadowMeshVisitor)(void*,const Re3ShadowMesh*);
typedef struct Re3ShadowFacts {
 uint32_t size,frame,now,player,pedestrian,visible,strength;int32_t model;
 uint64_t entity,geometry;
 Re3ShadowPoint position,minimum,maximum,sun,camera;
} Re3ShadowFacts;
typedef struct Re3ShadowDraw {uint32_t size,player,strength;uint64_t texture;Re3ShadowPoint position;float radius,draw_distance;} Re3ShadowDraw;
typedef struct Re3ShadowHost {
 uint32_t size,version;void* user;
 uint32_t (*geometry)(void*,uint64_t entity,uint64_t revision,Re3ShadowMeshVisitor,void*);
 uint64_t (*texture_upload)(void*,uint64_t existing,const uint8_t*,uint32_t resolution,uint32_t stride);
 void (*texture_close)(void*,uint64_t);
 uint32_t (*store)(void*,const Re3ShadowDraw*);
 float (*distance)(void*,float original);
} Re3ShadowHost;
typedef struct Re3ShadowService {
 uint32_t size,version;void* user;
 uint32_t (*store)(void*,const Re3ShadowHost*,const Re3ShadowFacts*);
 void (*release)(void*,const Re3ShadowHost*);
 uint32_t (*queue_limit)(void*,uint32_t capacity,uint32_t player);
 int32_t (*mode)(void*);
 uint32_t (*budget)(void*);
 uint32_t (*set_mode)(void*,int32_t);
 uint32_t (*set_budget)(void*,float);
} Re3ShadowService;
#endif
