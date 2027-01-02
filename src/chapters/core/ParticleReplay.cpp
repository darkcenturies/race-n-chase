#include "ParticleReplay.h"
#include <cmath>

namespace {
bool finitePose(const RncParticlePose& p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::isfinite(p.size) && std::isfinite(p.degrees) && std::isfinite(p.alpha) &&
           std::isfinite(p.intensity) && std::isfinite(p.age);
}

float mix(float a,float b,float t) {
    return a+(b-a)*t;
}
}

extern "C" int RncParticleSample(const RncParticleStep* step, uint32_t tick,
                                const RncParticlePose* current, float fraction, RncParticlePose* out) {
    if (!step || !current || !out || !(step->duration > 0) || !std::isfinite(step->duration) ||
        tick!=step->tick || !(fraction>=0 && fraction<=1)) return 0;
    const auto& a=step->start;
    const auto& b=step->end;
    if (current->x!=b.x || current->y!=b.y || current->z!=b.z || current->age!=b.age ||
        current->size!=b.size || current->alpha!=b.alpha || current->intensity!=b.intensity ||
        !finitePose(a) || !finitePose(b) || a.age>b.age) return 0;
    if (current->degrees!=b.degrees && std::remainder(current->degrees-b.degrees,360.f)!=0) return 0;
    if (fraction==1) { *out=*current; return 1; }
    if (fraction==0) { *out=a; return 1; }
    float turn=b.degrees-a.degrees;
    if (turn>180 || turn< -180) turn=std::remainder(turn,360.f);
    float angle=a.degrees+fraction*turn;
    if (angle<0 || angle>=360) {
        angle=std::fmod(angle,360.f);
        if (angle<0) angle+=360;
    }
    const RncParticlePose p={
        mix(a.x,b.x,fraction),mix(a.y,b.y,fraction),mix(a.z,b.z,fraction),
        mix(a.size,b.size,fraction),angle,mix(a.alpha,b.alpha,fraction),
        mix(a.intensity,b.intensity,fraction),mix(a.age,b.age,fraction)
    };
    if (!finitePose(p)) return 0;
    *out=p;
    return 1;
}
