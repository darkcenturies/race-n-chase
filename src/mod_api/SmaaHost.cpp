#ifdef RW_D3D9
#define WITHD3D
#endif
#include "common.h"
#include "SmaaHost.h"
extern void Re3SaveCutsceneSettings();
#include "SmaaService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "CutsceneMgr.h"
#include "Frontend.h"
#include "Timer.h"
#include "Camera.h"
#include "Entity.h"
#include "main.h"
#include "RwHelper.h"
#include <cmath>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
std::int8_t Re3CutsceneBlur = 1;
std::int8_t Re3CutsceneStopMotion = 0;
namespace {
const Re3SmaaService* Service(){const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));if(!c || c->size<RE3_CAMPAIGN_BYTES_THROUGH(smaa) || !c->smaa)return nullptr;const auto* s=c->smaa;return s->size>=sizeof(*s) && s->version==1?s:nullptr;}
#ifdef RW_D3D9
void Flush(void*){rw::d3d::flushCache();}
void Log(void*,const char* text){OutputDebugStringA(text);}
const Re3SmaaHost host{sizeof(host),1,nullptr,Flush,Log};
RwRaster *heldFrame=nullptr,*heldSource=nullptr;
uint32_t heldAt=0,heldSeen=0;
bool heldReady=false;
float heldPosition[3]{},heldForward[3]{};
bool heldMotion=false;
void ReleaseHeld(){
 if(heldFrame)RwRasterDestroy(heldFrame);
 heldFrame=nullptr;heldSource=nullptr;heldReady=false;heldMotion=false;
}
bool CopyRaster(RwRaster* target,RwRaster* source){
 RwRasterPushContext(target);
 const bool copied=RwRasterRenderFast(source,0,0)!=nil;
 RwRasterPopContext();
 return copied;
}
void DrawHeld(RwRaster* source){
 DefinedState();
 RwRenderStateSet(rwRENDERSTATEFOGENABLE,(void*)FALSE);
 RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)FALSE);
 RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)FALSE);
 RwRenderStateSet(rwRENDERSTATETEXTUREFILTER,(void*)rwFILTERNEAREST);
 RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)rwBLENDONE);
 RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)rwBLENDZERO);
 RwRenderStateSet(rwRENDERSTATETEXTURERASTER,source);
 RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)FALSE);
 RwIm2DVertex quad[4]{};
 const float w=float(source->width),h=float(source->height);
 // Match the native post-effect quad and sample the entire captured frame.
 const float offset=RwRasterGetDepth(source)==16?HALFPX:-HALFPX;
 const float u[]{0.f,0.f,1.f,1.f},v[]{0.f,1.f,1.f,0.f};
 const float nearClip=RwCameraGetNearClipPlane(Scene.camera);
 for(int i=0;i<4;++i){
  RwIm2DVertexSetScreenX(&quad[i],u[i]*w+offset);
  RwIm2DVertexSetScreenY(&quad[i],v[i]*h+offset);
  RwIm2DVertexSetScreenZ(&quad[i],RwIm2DGetNearScreenZ());
  RwIm2DVertexSetCameraZ(&quad[i],nearClip);
  RwIm2DVertexSetRecipCameraZ(&quad[i],1.f/nearClip);
  RwIm2DVertexSetU(&quad[i],u[i],1.f/nearClip);
  RwIm2DVertexSetV(&quad[i],v[i],1.f/nearClip);
  RwIm2DVertexSetIntRGBA(&quad[i],255,255,255,255);
 }
 RwImVertexIndex indices[]{0,1,2,0,2,3};
 RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST,quad,4,indices,6);
 RwRenderStateSet(rwRENDERSTATETEXTURERASTER,nil);
 DefinedState();
}
bool CameraCut(const CVector& position,const CVector& forward,uint32_t now){
 const float p[]{position.x,position.y,position.z},f[]{forward.x,forward.y,forward.z};
 bool cut=false;
 if(heldMotion){
  float delta=0,dot=0,a=0,b=0;
  for(int i=0;i<3;++i){const float v=p[i]-heldPosition[i];delta+=v*v;dot+=f[i]*heldForward[i];a+=f[i]*f[i];b+=heldForward[i]*heldForward[i];}
  const uint32_t elapsed=now-heldSeen;
  cut=elapsed>0 && elapsed<=250 && (delta>64.f || (a>.5f && b>.5f && dot/std::sqrt(a*b)<.5f));
 }
 for(int i=0;i<3;++i){heldPosition[i]=p[i];heldForward[i]=f[i];}
 heldSeen=now;heldMotion=true;
 return cut;
}
void PresentStopMotion(){
 if(!Re3CutsceneStopMotion || !CCutsceneMgr::IsCutsceneProcessing() || FrontEndMenuManager.m_bMenuActive){
  if(heldFrame)ReleaseHeld();
  return;
 }
 auto* raster=RwCameraGetRaster(Scene.camera);
 if(!raster)return;
 if(heldFrame && (heldSource!=raster || heldFrame->width!=raster->width || heldFrame->height!=raster->height))
  ReleaseHeld();
 if(!heldFrame){
  heldFrame=RwRasterCreate(raster->width,raster->height,raster->depth,rwRASTERTYPECAMERATEXTURE);
  if(!heldFrame)return;
  heldSource=raster;
 }
 const auto now=CTimer::GetTimeInMilliseconds();
 const bool cut=CameraCut(TheCamera.GetPosition(),TheCamera.GetForward(),now);
 if(now<heldAt)heldReady=false;
 if(!heldReady || cut || now-heldAt>=83){
  if(!CopyRaster(heldFrame,raster))return;
  heldAt=now;heldReady=true;
 }
 DrawHeld(heldFrame);
}
#endif
}
#ifdef RW_D3D9
namespace rw {namespace d3d {extern void (*re3PostAAReleaseProvider)();extern void* re3InkShaders[3];extern void* re3InkPigment;extern bool re3InkVehicleDraw;}}
namespace rw {namespace d3d {extern bool re3InkBloodDraw;extern bool (*re3BloodBegin)();extern void (*re3BloodEnd)();}}
namespace {
bool BloodBegin(){const auto* s=Service();return s && s->blood_begin && s->blood_begin(s->user)!=0;}
void BloodEnd(){const auto* s=Service();if(s && s->blood_end)s->blood_end(s->user);}
}
#endif
void Re3SmaaSceneEnd(){
#ifdef RW_D3D9
 for(auto& p:rw::d3d::re3InkShaders)p=nullptr;rw::d3d::re3InkPigment=nullptr;
 rw::d3d::re3InkBloodDraw=false;
#endif
}
void Re3SmaaRelease(){
#ifdef RW_D3D9
 ReleaseHeld();
#endif
 Re3SmaaSceneEnd();const auto* s=Service();if(s && s->release)s->release(s->user);
}
void Re3SmaaSceneBegin(){
#ifdef RW_D3D9
 Re3SmaaSceneEnd();rw::d3d::re3BloodBegin=nullptr;rw::d3d::re3BloodEnd=nullptr;if(!CCutsceneMgr::IsCutsceneProcessing() || FrontEndMenuManager.m_bMenuActive)return;
 const auto* s=Service();Re3SmaaSurface surface{};surface.size=sizeof(surface);
 if(!s || !s->surface || !s->surface(s->user,rw::d3d::d3ddevice,&surface))return;
 for(int i=0;i<3;++i)rw::d3d::re3InkShaders[i]=surface.shaders[i];rw::d3d::re3InkPigment=surface.pigment;
 if(s->blood_frame && s->blood_begin && s->blood_end){s->blood_frame(s->user,rw::d3d::d3ddevice);rw::d3d::re3BloodBegin=BloodBegin;rw::d3d::re3BloodEnd=BloodEnd;}
#endif
}
Re3SmaaVehicleScope::Re3SmaaVehicleScope(CEntity* entity):previous(false){
#ifdef RW_D3D9
 previous=rw::d3d::re3InkVehicleDraw;if(entity && entity->IsVehicle())rw::d3d::re3InkVehicleDraw=true;
#endif
}
Re3SmaaVehicleScope::~Re3SmaaVehicleScope(){
#ifdef RW_D3D9
 rw::d3d::re3InkVehicleDraw=previous;
#endif
}
bool Re3SmaaCutsceneInkEnabled(){const auto* s=Service();return CCutsceneMgr::IsCutsceneProcessing() && !FrontEndMenuManager.m_bMenuActive && s && s->setting && s->setting(s->user,2)>0;}
bool Re3SmaaCutsceneBlurEnabled(){
 // Scripted letterbox shots can continue after the cinematic file ends.
 if(!CCutsceneMgr::IsCutsceneProcessing() && !TheCamera.m_WideScreenOn)return true;
 const auto* s=Service();
 if(s && s->setting)return s->setting(s->user,4)!=0;
 return Re3CutsceneBlur!=0;
}
void Re3SmaaBloodDraw(bool enabled){
#ifdef RW_D3D9
 rw::d3d::re3InkBloodDraw=enabled;
#endif
}
void Re3SmaaRender(bool hud){
#ifdef RW_D3D9
 rw::d3d::re3PostAAReleaseProvider=Re3SmaaRelease;
 const auto* s=Service();
 if(!s || !s->render){
  if(!hud)PresentStopMotion();
  return;
 }
 const auto p=TheCamera.GetPosition(),f=TheCamera.GetForward();const Re3SmaaFrame frame{sizeof(frame),1,hud?1u:0u,rw::d3d::d3ddevice,CCutsceneMgr::IsCutsceneProcessing() && !FrontEndMenuManager.m_bMenuActive ? 1u:0u,CTimer::GetTimeInMilliseconds(),{p.x,p.y,p.z},{f.x,f.y,f.z},TheCamera.m_BlurType==MOTION_BLUR_INTRO3?1u:TheCamera.m_BlurType==MOTION_BLUR_INTRO4?2u:TheCamera.m_BlurType==MOTION_BLUR_SECURITY_CAM?3u:0u};s->render(s->user,&host,&frame);
#endif
}
int Re3SmaaSetting(unsigned id){
#ifdef RW_D3D9
 const auto* s=Service();
 if(s && s->setting)return s->setting(s->user,id);
 if(id==4)return Re3CutsceneBlur;
 if(id==5)return Re3CutsceneStopMotion;
 return 0;
#else
 return 0;
#endif
}
bool Re3SmaaSetSetting(unsigned id,int value){
#ifdef RW_D3D9
 const auto* s=Service();
 if(s && s->set_setting)return s->set_setting(s->user,id,value)!=0;
 if(value<0 || value>1)return false;
 if(id==4){Re3CutsceneBlur=std::int8_t(value);Re3SaveCutsceneSettings();return true;}
 if(id==5){Re3CutsceneStopMotion=std::int8_t(value);Re3SaveCutsceneSettings();return true;}
 return false;
#else
 return false;
#endif
}
