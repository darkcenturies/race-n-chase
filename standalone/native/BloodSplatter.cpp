#include "RncPlugin.h"
RNC_EXPORT void Particle(bool large, float& size, float& velocity) {
    size *= large ? 1.45f : 1.95f;
    velocity = 1.18f;
}
RNC_EXPORT bool Pool(int sample, float& width, float& length) {
    width = .155f;
    length = -.12f;
    return sample==4 || sample==5 || sample==7;
}
