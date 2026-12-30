#pragma once
#include "EffectsService.h"
class CVector;
struct CRegisteredCorona;
class CEntity;
enum class Re3LightKind : unsigned char { None,Traffic,World,Vehicle,Rear,Street };
extern Re3LightKind Re3EffectsLightClass;
Re3LightKind Re3EffectsFixtureLightKind(CEntity*);
struct Re3EffectsLightScope {
    Re3LightKind previous;
    explicit Re3EffectsLightScope(Re3LightKind kind):previous(Re3EffectsLightClass){Re3EffectsLightClass=kind;}
    ~Re3EffectsLightScope(){Re3EffectsLightClass=previous;}
};
struct Re3EffectsVehicleScope {
    bool previous;
    explicit Re3EffectsVehicleScope(CEntity* entity);
    ~Re3EffectsVehicleScope();
};
bool Re3EffectsHasHaloProvider();
bool Re3EffectsAlphaLightingActive();
float Re3EffectsAlphaSpriteBrightness(float original,bool traffic=false);
struct Re3FixtureLightSettings {
    const Re3EffectsService* service;
    uint32_t revision;
    float gain;
};
Re3FixtureLightSettings Re3EffectsFixtureLightSettings(float brightness);
void Re3EffectsAlphaWeather(Re3EffectsWeather&);
float Re3EffectsAlphaDynamicAmbient(float original,int channel);
void Re3EffectsAlphaCoronaColour(unsigned char&,unsigned char&,unsigned char&);
bool Re3EffectsAlphaCompactRear();
float Re3EffectsAlphaRearCoreSize();
void Re3EffectsAlphaPointLight(unsigned char,float&,float&,float&,float&);
void Re3EffectsAlphaSurface(unsigned char,float&,float&,float&,float&,unsigned char&,unsigned char&,unsigned char&);
Re3EffectsHalo Re3EffectsHaloPolicy(const CRegisteredCorona&, Re3LightKind, float fog);
void Re3EffectsAlphaHalo(const CRegisteredCorona&,Re3LightKind,const CVector&,float,float,float,int,float);
float Re3EffectsAlphaVehicleShininess();
float Re3EffectsAlphaVehicleSpecularity();
float Re3EffectsAlphaVehicleEnv(float);
float Re3EffectsAlphaVehicleFallbackReflection();
void* Re3EffectsAlphaVehicleTexture();
void* Re3EffectsAlphaVehicleFrame();
float Re3EffectsHeadlightSize(float original,bool streak);
void Re3EffectsGraphicsProcess();
void Re3EffectsGraphicsLights();
void Re3EffectsGraphicsFilter(float&,float&,float&,float&);
float Re3EffectsGraphicsFarClip(float);
float Re3EffectsGraphicsFogStart(float,float);
float Re3EffectsGraphicsFogEnd(float,float);
int Re3EffectsGraphicsAnisotropy(int maximum);
int Re3EffectsSetting(unsigned id);
bool Re3EffectsSetSetting(unsigned id,int value);
unsigned Re3EffectsBlurAlpha(unsigned original,bool ordinary,bool letterboxed);

bool Re3EffectsTimedBlur();
Re3EffectsBlurFrame Re3EffectsBlurUpdate(double now,bool enabled,int mode,bool cut);
Re3EffectsBlurWeights Re3EffectsBlurWeightsFor(double tint,double overlay,double motion,double seconds);
void Re3EffectsBlurReset();
void Re3EffectsPostDefaults();
#ifdef RW_D3D11
void* Re3EffectsD3D11BlurCreate();
void Re3EffectsD3D11BlurDestroy(void*);
void Re3EffectsD3D11BlurBind(void*,const float* current,const float* history);
void Re3EffectsD3D11BlurUnbind();
#endif
