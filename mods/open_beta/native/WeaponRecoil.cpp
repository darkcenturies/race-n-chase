#include "RncPlugin.h"
#include <cmath>
RNC_EXPORT float Sample(unsigned age) {
    if (age > 245) return 0.f;
    const float u = age / 1000.f;
    const float t = u / .039f;
    const float pulse = age ? t * std::exp(1.f-t) : .21f;
    return pulse - .139f * std::exp(-((u-.189f)*(u-.189f))/.0012f);
}
RNC_EXPORT float Angle(int joint, float strength) {
    constexpr float motion[] = {.073f, .141f, .105f};
    return motion[joint] * strength;
}
