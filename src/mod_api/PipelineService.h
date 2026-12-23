#ifndef RE3_PIPELINE_SERVICE_H
#define RE3_PIPELINE_SERVICE_H
#include <stdint.h>
/* Plain snapshots and borrowed shader bytes. Renderer ownership never crosses
 * this interface; native creates/destroys shaders and camera resources. */
typedef struct Re3PipelineShader {const uint8_t* bytes;uint32_t length;} Re3PipelineShader;
typedef struct Re3PipelineLight {uint32_t type;float position[3],direction[3],radius,colour[3];} Re3PipelineLight;
typedef struct Re3PipelineLights {uint32_t size,count;float positions[8][4],colours[8][4],directions[8][4];} Re3PipelineLights;
typedef struct Re3PipelineMaterial {uint32_t size,wreck;float reflective,shininess,specularity,parameters[4];} Re3PipelineMaterial;
typedef struct Re3PipelineCapture {uint32_t size,alpha_reference;float sky[4],distance;} Re3PipelineCapture;
typedef struct Re3PipelineService {
 uint32_t size,version;void* user;
 int32_t (*mode)(void*,uint32_t maximum);
 uint32_t (*set_mode)(void*,int32_t,uint32_t maximum);
 Re3PipelineShader (*shader)(void*,uint32_t);
 void (*lights)(void*,const float centre[3],float radius,const Re3PipelineLight*,uint32_t count,Re3PipelineLights*);
 void (*material)(void*,Re3PipelineMaterial*);
 void (*capture)(void*,Re3PipelineCapture*);
} Re3PipelineService;
#endif
