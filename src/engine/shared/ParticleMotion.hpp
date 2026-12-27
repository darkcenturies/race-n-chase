#pragma once
#include <cmath>
namespace gta2k {
struct ParticleMotion {float velocityTime,positionTime,forcePositionTime;};
// Fractional iterate of the original 30 FPS drift, damping and gravity step.
// One reference step remains exactly drift(v*step), then damp(v), then gravity.
inline ParticleMotion ParticleMotionStep(float step,int friction) {
    constexpr double reference=50.0/30.0;
    const double fraction=step/reference;
    const bool damp=friction==50||friction==80||friction==90||friction==95||friction==96||friction==99;
    if(!damp)return {step,step,float(reference*reference*fraction*(fraction-1.0)/2.0)};
    const double logBase=std::log(friction/100.0);
    const double loss=-std::expm1(logBase*reference);
    const double weight=-std::expm1(logBase*step)/loss;
    return {float(reference*weight),float(reference*weight),float(reference*reference*(fraction-weight)/loss)};
}
}
