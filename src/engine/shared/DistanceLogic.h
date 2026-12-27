#pragma once
#include <algorithm>
#include <cmath>
namespace gta2k {
inline float DistanceScale(float value,float maximum){
    return std::isfinite(value)?std::clamp(value,1.f,maximum):1.f;
}
inline int PopulationExtensionBudget(float nativeLimit,float scale){
    if(!std::isfinite(nativeLimit) || nativeLimit<=0)return 0;
    return int(std::floor(nativeLimit*(DistanceScale(scale,3)-1)));
}
inline float ShadowFade(float distance,float limit){
    if(!std::isfinite(distance) || !std::isfinite(limit) || limit<=0)return 0;
    return std::clamp((limit-distance)/(limit*.25f),0.f,1.f);
}
}
