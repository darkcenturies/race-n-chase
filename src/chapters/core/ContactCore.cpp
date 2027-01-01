#include "ContactCore.h"
#include "CoreTrace.h"

extern "C" float RncContactSpeed(float massA, float speedA, float massB, float speedB) {
    RncCoreHit(16);
    return (massA * speedA + massB * speedB) / (massA + massB);
}

extern "C" float RncContactRebound(float center, float speed, float elasticity, int form) {
    RncCoreHit(16);
    // Halving before the product can round differently near the limits of float.
    if (form == RNC_CONTACT_SUM) return center - (speed - center) * elasticity / 2.0f;
    return center - elasticity * (speed - center);
}

extern "C" void RncContactFriction(float center, float massA, float speedA, float massB, float speedB,
                                   float limit, int limitSecond, float* impulseA, float* impulseB) {
    RncCoreHit(16);
    float a = (center - speedA) * massA;
    float b = (center - speedB) * massB;
    if (a < -limit) a = -limit;
    // Some original paths repeat the first clamp, leaving the second impulse unbounded.
    if (limitSecond && b > limit) b = limit;
    *impulseA = a;
    *impulseB = b;
}

extern "C" float RncContactSlipSquared(float lateral, float forward) {
    RncCoreHit(16);
    return lateral * lateral + forward * forward;
}

extern "C" void RncContactTraction(float* lateral, float* forward, float adhesion,
                                   float loss, float magnitude, int order) {
    RncCoreHit(16);
    // The caller tests saturation and supplies the native square root.
    const float scale = order == RNC_TRACTION_LOSS_FIRST
        ? adhesion * loss / magnitude : adhesion / magnitude * loss;
    *lateral *= scale;
    *forward *= scale;
}
