#pragma once
#include <algorithm>
namespace re3settings {
constexpr float ScrollLeft=626,ScrollRight=640,ScrollTop=64,ScrollBarHeight=263;
inline float ScrollBottom(int visible,float step){return ScrollTop+float(std::max(1,visible))*step;}
inline int ScrollMaximum(int count,int visible){return std::max(0,count-std::max(1,visible));}
inline int ScrollShift(int first,int count,int visible,int delta){return std::clamp(first+delta,0,ScrollMaximum(count,visible));}
inline int ScrollFromFraction(int count,int visible,float fraction){return int(std::clamp(fraction,0.f,1.f)*float(ScrollMaximum(count,visible))+.5f);}
inline int KeepRowVisible(int selected,int first,int visible,int count){
 if(count<=0)return 0;
 selected=std::clamp(selected,0,count-1);
 visible=std::max(1,visible);
 if(selected==count-1)return selected;
 if(selected<first)return first;
 if(selected>=first+visible)return std::min(count-1,first+visible-1);
 return selected;
}
}
