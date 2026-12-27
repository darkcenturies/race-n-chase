#pragma once
#include <algorithm>
#include <cmath>
namespace gta2k {
inline float ShadowCaptureRadius(float original,float extent,float height,float sunX,float sunY,float sunZ){
    if(!std::isfinite(extent+height+sunX+sunY+sunZ) || sunZ<=0)return original;
    const float reach=(std::max)(std::abs(sunX),std::abs(sunY))*height/sunZ;
    return (std::max)(original,extent+reach+.25f);
}
}
