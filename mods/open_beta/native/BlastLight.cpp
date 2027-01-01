#include "RncPlugin.h"
#include "WorldLighting.h"
using DWORD = unsigned long;
#include "BlastCode.inc"

RNC_EXPORT const DWORD* Shader() { return blastCode; }
RNC_EXPORT float Power(bool vehicle, int remaining, float distance2) {
    return WorldLighting::Explosion().Power(vehicle,remaining,distance2);
}
