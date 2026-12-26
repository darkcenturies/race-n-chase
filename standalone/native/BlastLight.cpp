#include "RncPlugin.h"
#include <algorithm>
using DWORD = unsigned long;
#include "BlastCode.inc"

RNC_EXPORT const DWORD* Shader() { return blastCode; }
RNC_EXPORT float Power(bool vehicle, int remaining, float distance2) {
    if (distance2 >= 100.f*100.f) return 0.f;
    const int duration = vehicle ? 4250 : 750;
    const float fade = std::clamp(1.f-(duration-remaining)/680.f,0.f,1.f);
    return fade*fade;
}
