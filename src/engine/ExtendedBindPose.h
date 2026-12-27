#pragma once
#include <array>
#include <cmath>
namespace extended {
// Input is the conventional column rotation matrix; output is x,y,z,w.
inline std::array<float,4> BindQuaternion(const float a[3][3]) {
    std::array<float,4> q{};
    float trace = a[0][0]+a[1][1]+a[2][2];
    if (trace > 0.0f) {
        float scale = 2.0f*std::sqrt(trace+1.0f);
        q[3] = 0.25f*scale;
        q[0] = (a[2][1]-a[1][2])/scale;
        q[1] = (a[0][2]-a[2][0])/scale;
        q[2] = (a[1][0]-a[0][1])/scale;
    } else {
        int axis = a[1][1]>a[0][0] ? 1 : 0;
        if (a[2][2]>a[axis][axis]) axis=2;
        int next=(axis+1)%3, last=(axis+2)%3;
        float scale=2.0f*std::sqrt(1.0f+a[axis][axis]-a[next][next]-a[last][last]);
        q[axis]=0.25f*scale;
        q[next]=(a[next][axis]+a[axis][next])/scale;
        q[last]=(a[last][axis]+a[axis][last])/scale;
        q[3]=(a[last][next]-a[next][last])/scale;
    }
    return q;
}
}
