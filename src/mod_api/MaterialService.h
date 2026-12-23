#ifndef RE3_MATERIAL_SERVICE_H
#define RE3_MATERIAL_SERVICE_H
#include <stdint.h>
/* A copied surface description; no RenderWare material or texture escapes.
 * RGBA uses 0xRRGGBBAA. Names are bounded, terminated native texture names.
 * The host owns material cloning/references and original geometry/UV arrays. */
typedef struct Re3VehicleSurface {
    uint32_t size,rgba;
    float coefficient;
    char texture[33],mask[33];
} Re3VehicleSurface;
typedef struct Re3MaterialService {
    uint32_t size,version;
    void* user;
    uint32_t (*split)(void*,const Re3VehicleSurface*);
    float (*coefficient)(void*,const Re3VehicleSurface*,uint32_t atlas,float u,float v);
} Re3MaterialService;
#endif
