#pragma once
#include "common.h"
#include "PipelineService.h"
class CEntity;
extern bool Re3PipelineWreckRendering;
void Re3PipelineWreckState(CEntity*);
struct Re3PipelineReflectionScope {bool previous;explicit Re3PipelineReflectionScope(RpAtomic*);~Re3PipelineReflectionScope();};
int Re3PipelineMode();
bool Re3PipelineSetMode(int);
void Re3PipelineSync();
Re3PipelineShader Re3PipelineShaderCode(unsigned);
void Re3PipelineSelectLights(const float centre[3],float radius,const Re3PipelineLight*,unsigned count,Re3PipelineLights*);
Re3PipelineMaterial Re3PipelineMaterialPlan(float reflective,float shininess,float specularity);
Re3PipelineCapture Re3PipelineCapturePlan(float red,float green,float blue);
void Re3DrawWaterReflectionCoronas(RwCamera*,float level,float range);
#ifdef RW_D3D9
namespace CustomPipes {
    bool Re3PipelineSphereRender();
    bool Re3PipelineWaterSphereRender(RwCamera*,const CVector&);
    struct WaterPlanarCapture {
        void* vertex;
        void* pixel;
        float level;
        float range;
        bool vehiclesOnly=false;
    };
    bool Re3PipelineWaterPlanarRender(RwCamera*,const WaterPlanarCapture&);
}
#endif
