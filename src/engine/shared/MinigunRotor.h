#pragma once
#include <array>
#include <cmath>
#include <algorithm>

namespace gta2k_minigun {
// Classic VC minigun receiver and minigun2 vertex ranges in the joined export.
constexpr unsigned BodyVertices = 802, RotorVertices = 252;
constexpr std::array<float,3> Pivot{.829f,-.001f,.226f};
constexpr std::array<float,3> Axis{.87248859f,-.06975989f,.48362922f};
inline std::array<float,3> Rotate(std::array<float,3> v, float angle, bool position) {
    if(position)for(int i=0;i<3;++i)v[i]-=Pivot[i];
    const float c=std::cos(angle),s=std::sin(angle);
    const float dot=Axis[0]*v[0]+Axis[1]*v[1]+Axis[2]*v[2];
    const std::array<float,3> cross{Axis[1]*v[2]-Axis[2]*v[1],
        Axis[2]*v[0]-Axis[0]*v[2],Axis[0]*v[1]-Axis[1]*v[0]};
    for(int i=0;i<3;++i)v[i]=v[i]*c+cross[i]*s+Axis[i]*dot*(1-c)+(position?Pivot[i]:0.f);
    return v;
}
struct Spin {
    float angle=0.f, speed=0.f;
    void Step(float seconds, bool firing) {
        const float dt=std::clamp(seconds,0.f,.1f);
        const float target=firing?18.f:0.f; // radians/second, independent of FPS
        const float step=(firing?90.f:36.f)*dt;
        const float next=speed+std::clamp(target-speed,-step,step);
        angle=std::fmod(angle+(speed+next)*.5f*dt,6.28318530718f);
        speed=next;
    }
};
}
