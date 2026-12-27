#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace gta2k {
inline float PreviewZoom(float value,float multiplier){
    return std::isfinite(value)&&std::isfinite(multiplier)?std::clamp(value*multiplier,.65f,2.25f):1.f;
}
inline void MapPalettePixel(unsigned char* p,int palette){
    if(!palette||!p[3])return;
    const unsigned char roads[][3]={{0,0,0},{180,202,222},{98,115,129},{227,218,191}};
    const unsigned char water[][3]={{0,0,0},{34,69,104},{12,25,39},{94,142,164}};
    if(palette<1||palette>3)return;
    const bool blue=p[2]>p[0]&&p[2]>p[1];
    const auto* target=blue?water[palette]:roads[palette];
    const float shade=.55f+.45f*(std::max)({p[0],p[1],p[2]})/255.f;
    for(int c=0;c<3;++c)p[c]=static_cast<unsigned char>(target[c]*shade);
}
inline unsigned PageIndex(unsigned index,int direction,unsigned count){
    return count?unsigned((int(index%count)+int(count)+direction%int(count))%int(count)):0;
}
}
