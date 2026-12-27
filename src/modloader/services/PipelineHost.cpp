#include "common.h"
#include "PipelineHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Entity.h"
#include "VisibilityPlugins.h"
#include "custompipes.h"
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
bool Re3PipelineWreckRendering=false;
namespace {
const Re3PipelineService* Service(){const auto* h=Re3GetModApi(1);if(!h || !h->service)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(h->service("gta2k-campaign",1));if(!c || c->size<RE3_CAMPAIGN_BYTES_THROUGH(pipeline) || !c->pipeline)return nullptr;const auto* s=c->pipeline;return s->size>=sizeof(*s) && s->version==1?s:nullptr;}
#if defined(RW_D3D9)
constexpr unsigned maximum=3;
#elif defined(RW_D3D11)
constexpr unsigned maximum=0;
#else
constexpr unsigned maximum=1;
#endif
}
int Re3PipelineMode(){const auto* s=Service();return s && s->mode?s->mode(s->user,maximum):0;}
bool Re3PipelineSetMode(int value){const auto* s=Service();if(!s || !s->set_mode || !s->set_mode(s->user,value,maximum))return false;Re3PipelineSync();return true;}
void Re3PipelineSync(){
#ifdef EXTENDED_PIPELINES
 if(Service())CustomPipes::VehiclePipeSwitch=Re3PipelineMode();
#endif
}
Re3PipelineShader Re3PipelineShaderCode(unsigned id){const auto* s=Service();return s && s->shader?s->shader(s->user,id):Re3PipelineShader{};}
void Re3PipelineSelectLights(const float centre[3],float radius,const Re3PipelineLight* lights,unsigned count,Re3PipelineLights* out){const auto* s=Service();if(s && s->lights)s->lights(s->user,centre,radius,lights,count,out);}
Re3PipelineMaterial Re3PipelineMaterialPlan(float reflective,float shininess,float specularity){Re3PipelineMaterial out{sizeof(out),Re3PipelineWreckRendering?1u:0u,reflective,shininess,specularity,{}};const auto* s=Service();if(s && s->material)s->material(s->user,&out);return out;}
Re3PipelineCapture Re3PipelineCapturePlan(float r,float g,float b){Re3PipelineCapture out{sizeof(out),0,{r,g,b,255},0};const auto* s=Service();if(s && s->capture)s->capture(s->user,&out);return out;}
void Re3PipelineWreckState(CEntity* entity){if(!entity || !entity->IsVehicle() || !entity->m_rwObject || RwObjectGetType(entity->m_rwObject)!=rpCLUMP)return;bool wreck=entity->bRenderScorched || entity->GetStatus()==STATUS_WRECKED;RpClumpForAllAtomics(entity->GetClump(),[](RpAtomic* atomic,void* data){CVisibilityPlugins::SetAtomicVehicleWreck(atomic,*static_cast<bool*>(data));return atomic;},&wreck);}
Re3PipelineReflectionScope::Re3PipelineReflectionScope(RpAtomic* atomic):previous(Re3PipelineWreckRendering){Re3PipelineWreckRendering=CVisibilityPlugins::GetAtomicVehicleWreck(atomic);}
Re3PipelineReflectionScope::~Re3PipelineReflectionScope(){Re3PipelineWreckRendering=previous;}
