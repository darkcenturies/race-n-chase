#pragma once
#include "WeaponBindings.h"
#include <array>
#include <cmath>
#include <algorithm>

namespace gta2k_minigun {
inline std::array<float,3> Rotate(std::array<float,3> v, float angle, bool position,
                                   const WeaponBindings::Rotor& settings) {
    const auto& Pivot=settings.pivot;
    const auto& Axis=settings.axis;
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
        const auto& settings=WeaponBindings::Get().rotor;
        const float target=firing?settings.speed:0.f; // radians/second, independent of FPS
        const float step=(firing?settings.accel:settings.brake)*dt;
        const float next=speed+std::clamp(target-speed,-step,step);
        angle=std::fmod(angle+(speed+next)*.5f*dt,6.28318530718f);
        speed=next;
    }
};
}
