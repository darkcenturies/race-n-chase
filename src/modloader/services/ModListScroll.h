#pragma once
#include <algorithm>
namespace re3mod {
constexpr int ModListVisible=9;
inline int ModListMaximum(int count){return std::max(0,count-ModListVisible);}
inline int ModListShift(int first,int count,int delta){return std::clamp(first+delta,0,ModListMaximum(count));}
inline int ModListFromFraction(int count,float fraction){return int(std::clamp(fraction,0.f,1.f)*ModListMaximum(count)+.5f);}
}
