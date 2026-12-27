#pragma once
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>
namespace gta2k {
struct GraphicsTweaks {
    bool enabled=true,fixDynamicBrightness=false;
    float worldAmbient=1, dynamicAmbient=1, directional=1, nightAmbient=1;
    float filter[4]={1,1,1,1},forceFilter[4]={-1,-1,-1,-1},nightFilter=1;
    float farClipMultiplier=1, fogStartMultiplier=1, fogEndMultiplier=1;
    float forceFarClip=-1, forceFogStart=-1, forceFogEnd=-1;
    int anisotropy=0; // 0 native maximum; 1/2/4/8/16 fixed; -1 smart.
    int filteringQuality=3; // Smart mode uses 2/4/8/16.
};
inline float GraphicsNumber(const wchar_t* text,float fallback,float low,float high){
    wchar_t* end=nullptr;const float n=std::wcstof(text,&end);
    if(end==text || !std::isfinite(n))return fallback;
    while(std::iswspace(*end))++end;
    return *end || n<low || n>high ? fallback:n;
}
inline float NightWeight(float hour){
    if(!std::isfinite(hour))return 0;
    hour=std::fmod(hour,24.f);if(hour<0)hour+=24;
    const float t=hour>=18?std::clamp((hour-18)/2,0.f,1.f):std::clamp((7-hour)/2,0.f,1.f);
    return t*t*(3-2*t);
}
inline float NightMultiplier(float multiplier,float hour){return 1+(multiplier-1)*NightWeight(hour);}
inline int GraphicsAnisotropy(int requested,int quality,int maximum){
    maximum=(std::max)(1,maximum);
    if(requested==0)return maximum;
    if(requested==-1)requested=2<<std::clamp(quality,0,3);
    if(requested!=1 && requested!=2 && requested!=4 && requested!=8 && requested!=16)return maximum;
    return (std::min)(requested,maximum);
}
inline float GraphicsDistance(float original,float forced,float multiplier,float low,float high){
    return std::clamp((forced>=0?forced:original)*multiplier,low,high);
}
inline float GraphicsFogStart(float original,float forced,float multiplier,float farClip){
    return GraphicsDistance(original,forced,multiplier,0,(std::max)(0.f,farClip-1));
}
inline float GraphicsFogEnd(float original,float forced,float multiplier,float start,float farClip){
    return GraphicsDistance(original,forced,multiplier,start+1,(std::max)(start+1,farClip));
}
inline float GraphicsFilter(float original,float forced,float multiplier){
    // Neutral settings preserve the native value without even rounding it.
    if(forced<0 && multiplier==1)return original;
    return std::clamp((forced>=0?forced:original)*multiplier,0.f,255.f);
}
}
