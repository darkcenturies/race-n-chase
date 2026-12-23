#pragma once
#include "GraphicsTweaksLogic.h"
namespace gta2k {
struct RoadReflections {
    bool enabled=true;
    float nightWetness=.8f,brightness=1.15f,width=1.f,length=1.4f;
};
struct RoadReflectionFrame {
    float rain=0,extra=0,wetness=0,width=1,length=1,brightness=1;
};
struct RoadReflectionPoint {float x,y,z;};
inline bool RoadReflectionReceiver(RoadReflectionPoint eye,RoadReflectionPoint light,float height,RoadReflectionPoint& point){
    const float road=light.z-height,above=eye.z-road;
    if(!std::isfinite(height) || height<0 || above<=0 || !std::isfinite(above))return false;
    // Intersect the eye-to-mirrored-light ray with the road plane. The
    // specular receiver is between the camera and lamp, not at the pole base.
    const float t=above/(above+height);
    point={eye.x+(light.x-eye.x)*t,eye.y+(light.y-eye.y)*t,road+.05f};
    return true;
}
inline RoadReflectionFrame RoadReflectionProfile(const RoadReflections& settings,float hour,float rain){
    RoadReflectionFrame result;
    result.rain=std::isfinite(rain)?std::clamp(rain,0.f,1.f):0;
    const float floor=settings.enabled?settings.nightWetness*NightWeight(hour):0;
    result.extra=(std::max)(0.f,floor-result.rain);
    result.wetness=result.rain+result.extra;
    const float mix=result.wetness>0?result.extra/result.wetness:0;
    result.width=1+(settings.width-1)*mix;
    result.length=1+(settings.length-1)*mix;
    result.brightness=settings.brightness;
    return result;
}
inline float RoadReflectionIntensity(const RoadReflectionFrame& frame,unsigned fade,bool groundVisible){
    // The original rainy-weather contribution remains exactly as authored.
    return (std::min)(255.f/230.f,
        frame.rain+(groundVisible?frame.extra*frame.brightness*(std::min)(fade,255u)/255.f:0.f));
}
}
