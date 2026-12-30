#define WITHWINDOWS
#include "common.h"
#include "crossplatform.h"
#include "EffectsHost.h"
#include "PipelineHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Clock.h"
#include "Weather.h"
#include "Timecycle.h"
#include "Lights.h"
#include "TxdStore.h"
#include "rpanisot.h"
#include "Frontend.h"
#include "Hud.h"
#include "postfx.h"
#include "TimecycleChoice.h"
#include "Coronas.h"
#include "PointLights.h"
#include "Shadows.h"
#include "Sprite.h"
#include "Vehicle.h"
#include "VehicleModelInfo.h"
#include <windows.h>
#include <algorithm>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
extern RwRGBAReal AmbientLightColourForFrame,AmbientLightColourForFrame_PedsCarsAndObjects,DirectionalLightColourForFrame;
namespace rw { namespace d3d { void gta2kSetFogEnd(float); } }
Re3LightKind Re3EffectsLightClass=Re3LightKind::None;
Re3LightKind Re3EffectsFixtureLightKind(CEntity* entity){
    const char* name=CModelInfo::GetModelInfo(entity->GetModelIndex())->GetModelName();
    const bool street=!strncmp(name,"streetlamp",10) || !strncmp(name,"Streetlamp",10) || !strncmp(name,"lamppost",8) || !strncmp(name,"lampost",7);
    return street?Re3LightKind::Street:Re3LightKind::World;
}
namespace {
bool wreckRendering=false;
uint32_t textureGeneration=~0u;
const Re3EffectsService* Service(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(effects) || !campaign->effects)return nullptr;
    const auto* api=campaign->effects;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
float Hour(){return CClock::GetHours()+CClock::GetMinutes()/60.f;}
Re3EffectsLight Light(){Re3EffectsLight out{};out.size=sizeof(out);out.kind=uint32_t(Re3EffectsLightClass);return out;}
Re3EffectsMaterial Material(float coefficient=0){
    Re3EffectsMaterial out{sizeof(Re3EffectsMaterial),Re3EffectsLightClass==Re3LightKind::Vehicle?1u:0u,(wreckRendering || Re3PipelineWreckRendering)?1u:0u,coefficient,1,1,0};
    if(const auto* api=Service())api->material(api->user,&out);return out;
}
RwTexture* FilterTexture(RwTexture* texture,void*){
    if(texture)RpAnisotTextureSetMaxAnisotropy(texture,Re3EffectsGraphicsAnisotropy(RpAnisotGetMaxSupportedMaxAnisotropy()));return texture;
}
void ApplyTextures(){CTxdStore::Re3ForAllTextures(FilterTexture);}
}
Re3EffectsVehicleScope::Re3EffectsVehicleScope(CEntity* entity):previous(wreckRendering){wreckRendering=entity && entity->IsVehicle() && (entity->bRenderScorched || static_cast<CVehicle*>(entity)->GetStatus()==STATUS_WRECKED);}
Re3EffectsVehicleScope::~Re3EffectsVehicleScope(){wreckRendering=previous;}
bool Re3EffectsHasHaloProvider(){return Service()!=nullptr;}
bool Re3EffectsAlphaLightingActive(){const auto* api=Service();return api && api->active(api->user);}
float Re3EffectsAlphaSpriteBrightness(float original,bool traffic){const auto* api=Service();return api?api->sprite(api->user,original,Hour(),traffic?1u:0u):original;}
Re3FixtureLightSettings Re3EffectsFixtureLightSettings(float brightness)
{
    const auto* api = Service();
    return {api, api ? api->generation(api->user) : 0u,
            (api ? api->sprite(api->user, brightness, Hour(), 0) : brightness) / 255.f};
}
void Re3EffectsAlphaWeather(Re3EffectsWeather& frame){
    const auto* api=Service();if(!api)return;
    auto supported=[](int weather){return weather==WEATHER_SUNNY || weather==WEATHER_CLOUDY?1.f:0.f;};
    const float before=supported(CWeather::OldWeatherType),after=supported(CWeather::NewWeatherType);
    const Re3EffectsWeatherFacts facts{sizeof(Re3EffectsWeatherFacts),Gta2kTimecycle==0?1u:0u,Hour(),before+(after-before)*CWeather::InterpolationValue};
    api->weather(api->user,&facts,&frame);
}
float Re3EffectsAlphaDynamicAmbient(float original,int channel){const auto* api=Service();return api?api->dynamic_ambient(api->user,original,channel,CWeather::LightningFlash?1u:0u):original;}
void Re3EffectsAlphaCoronaColour(unsigned char& r,unsigned char& g,unsigned char& b){
    const auto* api=Service();if(!api)return;auto value=Light();value.red=r;value.green=g;value.blue=b;api->corona(api->user,&value);r=uint8(value.red);g=uint8(value.green);b=uint8(value.blue);
}
bool Re3EffectsAlphaCompactRear(){return Re3EffectsLightClass==Re3LightKind::Rear && Re3EffectsAlphaLightingActive();}
float Re3EffectsAlphaRearCoreSize(){const auto* api=Service();return api?api->rear_size(api->user):1;}
void Re3EffectsAlphaPointLight(unsigned char type,float& radius,float& r,float& g,float& b){
    const auto* api=Service();if(!api || (type!=CPointLights::LIGHT_POINT && type!=CPointLights::LIGHT_DIRECTIONAL))return;
    auto value=Light();value.radius=radius;value.red=r;value.green=g;value.blue=b;api->point(api->user,&value);radius=value.radius;r=value.red;g=value.green;b=value.blue;
}
void Re3EffectsAlphaSurface(unsigned char type,float& fx,float& fy,float& sx,float& sy,unsigned char& r,unsigned char& g,unsigned char& b){
    const auto* api=Service();if(!api || type!=SHADOWTYPE_ADDITIVE)return;
    auto value=Light();value.red=r;value.green=g;value.blue=b;value.front_x=fx;value.front_y=fy;value.side_x=sx;value.side_y=sy;
    api->surface(api->user,&value);fx=value.front_x;fy=value.front_y;sx=value.side_x;sy=value.side_y;r=uint8(value.red);g=uint8(value.green);b=uint8(value.blue);
}
Re3EffectsHalo Re3EffectsHaloPolicy(const CRegisteredCorona& c, Re3LightKind kind, float fog)
{
    Re3EffectsHalo out{sizeof(out), uint32_t(kind), Hour(), c.size, fog, float(c.red), float(c.green), float(c.blue)};
    if (const auto* api = Service())
        if (gpCoronaTexture[CCoronas::TYPE_NORMAL]) api->halo(api->user, &out);
    return out;
}
void Re3EffectsAlphaHalo(const CRegisteredCorona& c,Re3LightKind kind,const CVector& screen,float w,float h,float fog,int fade,float recipZ){
    const auto out = Re3EffectsHaloPolicy(c,kind,fog);
    if (out.halo_radius <= 0.f) return;
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER,RwTextureGetRaster(gpCoronaTexture[CCoronas::TYPE_NORMAL]));
    CSprite::RenderOneXLUSprite(screen.x,screen.y,screen.z-1.5f,w*out.halo_radius*fog,h*out.halo_radius*fog,
        uint8(out.halo_red),uint8(out.halo_green),uint8(out.halo_blue),fade,recipZ,255);
    const float peak=(std::max)({float(c.red),float(c.green),float(c.blue),1.f});
    if(out.core_radius>0)CSprite::RenderOneXLUSprite(screen.x,screen.y,screen.z-1.5f,w*out.core_radius*fog,h*out.core_radius*fog,
        uint8(out.core_colour*c.red/peak),uint8(out.core_colour*c.green/peak),uint8(out.core_colour*c.blue/peak),fade,recipZ,255);
}
float Re3EffectsAlphaVehicleShininess(){return Material().shininess;}
float Re3EffectsAlphaVehicleSpecularity(){return Material().specularity;}
float Re3EffectsAlphaVehicleEnv(float value){return Material(value).coefficient;}
float Re3EffectsAlphaVehicleFallbackReflection(){return Material().fallback;}
void* Re3EffectsAlphaVehicleTexture(){return Re3EffectsLightClass==Re3LightKind::Vehicle && Re3EffectsAlphaLightingActive()?CVehicleModelInfo::ms_pEnvironmentMaps[0]:nullptr;}
void* Re3EffectsAlphaVehicleFrame(){extern RwFrame* pMatFxIdentityFrame;return pMatFxIdentityFrame;}
float Re3EffectsHeadlightSize(float original,bool streak){const auto* api=Service();return api?api->headlight_size(api->user,original,streak?1u:0u):original;}
void Re3EffectsGraphicsLights(){
    const auto* api=Service();if(!api)return;
    Re3EffectsLights value{sizeof(Re3EffectsLights),{AmbientLightColourForFrame.red,AmbientLightColourForFrame.green,AmbientLightColourForFrame.blue},
        {AmbientLightColourForFrame_PedsCarsAndObjects.red,AmbientLightColourForFrame_PedsCarsAndObjects.green,AmbientLightColourForFrame_PedsCarsAndObjects.blue},
        {DirectionalLightColourForFrame.red,DirectionalLightColourForFrame.green,DirectionalLightColourForFrame.blue}};
    value.lightning=CWeather::LightningFlash?1u:0u;
    const auto sun=CTimeCycle::GetSunDirection();value.sun[0]=sun.x;value.sun[1]=sun.y;value.sun[2]=sun.z;
    value.cloud=CWeather::CloudCoverage;value.fog=CWeather::Foggyness;value.rain=CWeather::Rain;
    api->lights(api->user,Hour(),&value);
    AmbientLightColourForFrame.red=value.ambient[0];AmbientLightColourForFrame.green=value.ambient[1];AmbientLightColourForFrame.blue=value.ambient[2];
    AmbientLightColourForFrame_PedsCarsAndObjects.red=value.dynamic[0];AmbientLightColourForFrame_PedsCarsAndObjects.green=value.dynamic[1];AmbientLightColourForFrame_PedsCarsAndObjects.blue=value.dynamic[2];
    DirectionalLightColourForFrame.red=value.directional[0];DirectionalLightColourForFrame.green=value.directional[1];DirectionalLightColourForFrame.blue=value.directional[2];
    if(pAmbient)RpLightSetColor(pAmbient,&AmbientLightColourForFrame);if(pDirect)RpLightSetColor(pDirect,&DirectionalLightColourForFrame);
    if(pDirect && value.override_direction){
        CVector direction(value.direction[0],value.direction[1],value.direction[2]);
        CVector up=CrossProduct(CVector(0,0,1),direction);up.Normalise();const auto right=CrossProduct(up,direction);
        RwMatrix matrix{};matrix.at={-direction.x,-direction.y,-direction.z};matrix.right={right.x,right.y,right.z};matrix.up={up.x,up.y,up.z};
        RwFrameTransform(RpLightGetFrame(pDirect),&matrix,rwCOMBINEREPLACE);
    }
}
void Re3EffectsGraphicsFilter(float& r,float& g,float& b,float& a){const auto* api=Service();if(!api)return;float values[]={r,g,b,a};api->filter(api->user,Hour(),values);r=values[0];g=values[1];b=values[2];a=values[3];}
float Re3EffectsGraphicsFarClip(float original){const auto* api=Service();return api?api->distance(api->user,RE3_EFFECT_FAR_CLIP,original,0,original):original;}
float Re3EffectsGraphicsFogStart(float original,float farClip){const auto* api=Service();return api?api->distance(api->user,RE3_EFFECT_FOG_START,original,original,farClip):original;}
float Re3EffectsGraphicsFogEnd(float start,float farClip){
    const auto* api=Service();const float value=api?api->distance(api->user,RE3_EFFECT_FOG_END,farClip,start,farClip):0;
#if defined(RW_D3D9) || defined(RW_D3D11)
    rw::d3d::gta2kSetFogEnd(value);
#endif
    return value>0?value:farClip;
}
int Re3EffectsGraphicsAnisotropy(int maximum){const auto* api=Service();return api?api->anisotropy(api->user,maximum):maximum;}
int Re3EffectsSetting(unsigned id){const auto* api=Service();return api?api->setting(api->user,id):0;}
bool Re3EffectsSetSetting(unsigned id,int value){const auto* api=Service();return api && api->set_setting(api->user,id,value);}
unsigned Re3EffectsBlurAlpha(unsigned original,bool ordinary,bool letterboxed){const auto* api=Service();return api?api->blur_alpha(api->user,original,ordinary?1u:0u,letterboxed?1u:0u):original;}
void Re3EffectsGraphicsProcess(){
    const auto* api=Service();if(!api)return;
    const auto key=api->reload_key(api->user);DWORD foreground=0;GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
    const unsigned modifiers=((GetAsyncKeyState(VK_CONTROL)&0x8000)?1:0)|((GetAsyncKeyState(VK_SHIFT)&0x8000)?2:0)|((GetAsyncKeyState(VK_MENU)&0x8000)?4:0);
    const Re3EffectsInput input{sizeof(Re3EffectsInput),key,modifiers,key && (GetAsyncKeyState(key)&0x8000)?1u:0u,foreground==GetCurrentProcessId()?1u:0u,FrontEndMenuManager.m_bMenuActive?1u:0u};
    if(api->process(api->user,&input)){static wchar text[]={'G','r','a','p','h','i','c','s',' ','s','e','t','t','i','n','g','s',' ','r','e','l','o','a','d','e','d','.',0};CHud::SetHelpMessage(text,false);}
    const auto next=api->generation(api->user);if(textureGeneration!=next){ApplyTextures();textureGeneration=next;}
}

bool Re3EffectsTimedBlur(){const auto* api=Service();return api && api->setting(api->user,RE3_EFFECT_TIMED_BLUR)!=0;}
Re3EffectsBlurFrame Re3EffectsBlurUpdate(double now,bool enabled,int mode,bool cut){Re3EffectsBlurFrame out{sizeof(out),0,1.0/30.0};if(const auto* api=Service())api->blur_update(api->user,now,enabled?1u:0u,mode,cut?1u:0u,&out);return out;}
Re3EffectsBlurWeights Re3EffectsBlurWeightsFor(double tint,double overlay,double motion,double seconds){Re3EffectsBlurWeights out{1,0};if(const auto* api=Service())api->blur_weights(api->user,tint,overlay,motion,seconds,&out);return out;}
void Re3EffectsBlurReset(){if(const auto* api=Service())api->blur_reset(api->user);}
void Re3EffectsPostDefaults(){if(const auto* api=Service()){CPostFX::EffectSwitch=api->setting(api->user,RE3_EFFECT_DEFAULT_FILTER);CPostFX::MotionBlurOn=api->setting(api->user,RE3_EFFECT_DEFAULT_MOTION)!=0;}}
