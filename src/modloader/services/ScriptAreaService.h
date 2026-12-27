#ifndef RE3_SCRIPT_AREA_SERVICE_H
#define RE3_SCRIPT_AREA_SERVICE_H
#include <stdint.h>
#include "DarkelService.h"
#include "MenuService.h"
typedef struct Re3ScriptThread {uint32_t size,ip,depth,main_size,space_size,mission_base;uint64_t token;char name[9];} Re3ScriptThread;
typedef struct Re3ScriptArea {uint32_t id;Re3DarkelPoint position;float radius;uint8_t alpha;uint16_t period;float fraction;} Re3ScriptArea;
typedef struct Re3ScriptMarker {uint32_t slot,id,start;uint64_t token;float size,standard_size;} Re3ScriptMarker;
typedef struct Re3ScriptAreaHost {
 uint32_t size,version,capacity;void* user;
 uint32_t (*alive)(void*,uint64_t);
 uint32_t (*hash)(void*,uint32_t begin,uint32_t size,uint64_t*);
 uint32_t (*place)(void*,const Re3ScriptArea*,Re3MenuColour,Re3ScriptMarker*);
 void (*update)(void*,const Re3ScriptMarker*,const Re3DarkelPoint*,float size,float standard_size);
 float (*ground)(void*,const Re3DarkelPoint*);
} Re3ScriptAreaHost;
typedef struct Re3ScriptMarkerRender {uint32_t size,layers;float scale;uint32_t light;float ambient,directional;} Re3ScriptMarkerRender;
typedef struct Re3ScriptAreaService {
 uint32_t size,version;void* user;
 uint64_t (*scope_begin)(void*,const Re3ScriptAreaHost*,const Re3ScriptThread*);
 void (*scope_end)(void*,uint64_t,const Re3ScriptThread*);
 uint64_t (*command_begin)(void*,const Re3ScriptThread*);
 void (*command_end)(void*,uint64_t);
 void (*forget)(void*,uint64_t);
 void (*reset)(void*);
 void (*queue)(void*,const Re3ScriptAreaHost*,const Re3ScriptThread*,const Re3ScriptArea*);
 void (*place)(void*,const Re3ScriptAreaHost*,const Re3ScriptArea*);
 void (*draw)(void*,const Re3ScriptAreaHost*,uint32_t replay);
 uint32_t (*loop)(void*,const Re3ScriptAreaHost*,const Re3ScriptThread*,uint32_t* low,uint32_t* high);
 const char* (*model)(void*,const char* original);
 void (*render)(void*,uint32_t role,Re3ScriptMarkerRender*);
 float (*ground_offset)(void*,uint32_t role,float original);
} Re3ScriptAreaService;
#endif
