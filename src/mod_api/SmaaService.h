#ifndef RE3_SMAA_SERVICE_H
#define RE3_SMAA_SERVICE_H
#include <stdint.h>
/* Device is the documented IDirect3DDevice9 COM interface, borrowed during
 * render. The module retains its own device reference while owning GPU data.
 * Native release is invoked before device reset/shutdown, while COM is valid. */
typedef struct Re3SmaaHost {uint32_t size,version;void* user;void (*flush)(void*);void (*log)(void*,const char*);} Re3SmaaHost;
typedef struct Re3SmaaFrame {uint32_t size,native_d3d9,hud;void* device;uint32_t cutscene,time_ms;float camera_position[3],camera_forward[3];uint32_t scripted_colour_cue;} Re3SmaaFrame;
typedef struct Re3SmaaSurface {uint32_t size;void* shaders[3];void* pigment;} Re3SmaaSurface;
typedef struct Re3SmaaService {
 uint32_t size,version;void* user;
 void (*render)(void*,const Re3SmaaHost*,const Re3SmaaFrame*);
 void (*release)(void*);
 int32_t (*setting)(void*,uint32_t);
 uint32_t (*set_setting)(void*,uint32_t,int32_t);
 uint32_t (*surface)(void*,void*,Re3SmaaSurface*);
 void (*blood_frame)(void*,void*);
 uint32_t (*blood_begin)(void*);
 void (*blood_end)(void*);
} Re3SmaaService;
#endif
