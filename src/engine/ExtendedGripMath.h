#pragma once
#include <array>
#include <algorithm>
#include <cmath>
namespace extended {
using GripVector=std::array<float,3>;
inline GripVector Add(GripVector a,GripVector b) {for(int i=0;i<3;++i)a[i]+=b[i];return a;}
inline GripVector Scale(GripVector a,float s) {for(auto& v:a)v*=s;return a;}
inline GripVector Sub(GripVector a,GripVector b) {return Add(a,Scale(b,-1));}
inline float Dot(GripVector a,GripVector b) {return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline GripVector Cross(GripVector a,GripVector b) {return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
inline float Length(GripVector a) {return std::sqrt(Dot(a,a));}
inline bool Unit(GripVector& a) {float n=Length(a);if(!std::isfinite(n)||n<.00001f)return false;a=Scale(a,1/n);return true;}
// Keep the authored elbow plane and both limb lengths. Out-of-reach targets
// stop at the reach limit instead of stretching the skinned forearm.
inline bool GripElbow(GripVector shoulder,GripVector elbow,GripVector wrist,
                      GripVector target,GripVector& bent,GripVector& reached) {
    const float upper=Length(Sub(elbow,shoulder)),lower=Length(Sub(wrist,elbow));
    auto axis=Sub(target,shoulder);float distance=Length(axis);
    if(upper<.0001f||lower<.0001f||!Unit(axis))return false;
    distance=std::max(std::abs(upper-lower)+.00001f,std::min(upper+lower-.00001f,distance));
    auto plane=Sub(Sub(elbow,shoulder),Scale(axis,Dot(Sub(elbow,shoulder),axis)));
    if(!Unit(plane)){plane=Cross(axis,{0,0,1});if(!Unit(plane)){plane=Cross(axis,{0,1,0});if(!Unit(plane))return false;}}
    const float along=(upper*upper-lower*lower+distance*distance)/(2*distance);
    const float height=std::sqrt(std::max(0.0f,upper*upper-along*along));
    bent=Add(shoulder,Add(Scale(axis,along),Scale(plane,height)));
    reached=Add(shoulder,Scale(axis,distance));return true;
}
// Shortest proper rotation from one limb direction to another (x,y,z,w).
inline std::array<float,4> GripTurn(GripVector from,GripVector to) {
    if(!Unit(from)||!Unit(to))return {0,0,0,1};
    const float dot=std::max(-1.0f,std::min(1.0f,Dot(from,to)));
    auto axis=Cross(from,to);
    if(dot<-.99999f){axis=Cross(from,{0,0,1});if(!Unit(axis)){axis=Cross(from,{0,1,0});Unit(axis);}return {axis[0],axis[1],axis[2],0};}
    const float n=std::sqrt(2*(1+dot));return {axis[0]/n,axis[1]/n,axis[2]/n,n/2};
}
}
