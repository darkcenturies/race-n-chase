#include "ContactCore.h"
#include "CoreTrace.h"
#include <cmath>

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

extern "C" float RncContactImpulse(float after, float before, float mass, int opposing) {
    RncCoreHit(16);
    const float change = after - before;
    return (opposing ? -change : change) * mass;
}

extern "C" float RncContactSurface(float speed, float weight, float limit) {
    RncCoreHit(16);
    const float impulse = -speed * weight;
    return impulse < -limit ? -limit : impulse;
}

namespace {
float clampAxis(float value, float limit) {
    // Match the native sign branches even for a negative input limit.
    if (value > 0.0f) return value > limit ? limit : value;
    return value < -limit ? -limit : value;
}
}

extern "C" int RncContactWheel(const RncWheelInput* input, RncWheelForces* wheel) {
    RncCoreHit(16);
    const auto& in = *input;
    auto& out = *wheel;
    out = {};
    out.braking = in.brake != 0.0f;
    out.driving = !out.braking && in.thrust != 0.0f;
    out.reversing = !out.braking && in.thrust < 0.0f;
    out.grip = in.adhesion * in.step;
    if (in.reducedGrip) {
        out.grip *= in.tractionLoss;
        if (in.spinning) out.grip *= in.spinLoss;
    }
    if (in.sideSpeed != 0.0f) {
        out.lateral = -in.sideSpeed / in.contacts * in.sideShare;
        if (in.damaged) out.lateral += in.kick * in.sideShare;
    }
    if (out.driving) {
        out.forward = in.thrust;
        out.lateral = clampAxis(out.lateral, out.grip);
    } else if (in.speed != 0.0f) {
        out.forward = -in.speed / in.contacts * in.forwardShare;
    }
    return !out.driving && !out.braking && in.speed != 0.0f;
}

extern "C" void RncContactBrake(const RncWheelInput* input, float resistance, RncWheelForces* wheel) {
    RncCoreHit(16);
    const bool clamp = input->order == RNC_TRACTION_NORMALIZE_FIRST
        ? resistance <= wheel->grip : !(resistance > wheel->grip);
    if (clamp) wheel->forward = clampAxis(wheel->forward, resistance);
    else if (std::fabs(input->speed) > input->lockSpeed) wheel->state = RNC_WHEEL_LOCKED;
}

extern "C" int RncContactSkid(const RncWheelInput* input, RncWheelForces* wheel, float squared,
                               float* loss, float* lateralScale) {
    RncCoreHit(16);
    const auto& in = *input;
    const float gripSquared = wheel->grip * wheel->grip;
    *lateralScale = 1.0f;
    if (squared > gripSquared) {
        if (wheel->state != RNC_WHEEL_LOCKED) {
            const bool spin = in.spinTest == RNC_SPIN_SPEED ? in.speed < in.spinThreshold
                : std::fabs(wheel->forward) > wheel->grip * in.spinThreshold;
            wheel->state = wheel->driving && spin ? RNC_WHEEL_SPINNING : RNC_WHEEL_SKIDDING;
        }
        *loss = in.alreadySkidding ? 1.0f : in.tractionLoss;
        if (wheel->state == RNC_WHEEL_SPINNING && (!in.alreadySkidding || in.repeatSpinLoss))
            *loss *= in.spinLoss;
        if (in.sideGrip < 1.0f) *lateralScale = in.sideGrip;
        return 1;
    }
    if (in.sideGrip < 1.0f) {
        const float side = in.alreadySkidding ? in.sideGrip : in.sideGrip * in.tractionLoss;
        const float limit = wheel->grip * side;
        const float threshold = in.order == RNC_TRACTION_NORMALIZE_FIRST
            ? gripSquared * side * side : limit * limit;
        if (squared > threshold) *lateralScale = limit / std::sqrt(squared);
    }
    return 0;
}

extern "C" void RncContactForces(float speed, float turnSpeed, float mass, float turnMass,
                                 float armSquared, float* impulse, float* turnImpulse) {
    RncCoreHit(16);
    const float effectiveMass = 1.0f / (1.0f / mass + armSquared / turnMass);
    *impulse = speed * mass;
    *turnImpulse = turnSpeed * effectiveMass;
}

extern "C" int RncContactAxes(const RncWheelForces* wheel, const RncContactVector* forward,
                              const RncContactVector* right, float antiDive, float driveScale, int order,
                              RncContactVector* move, RncContactVector* turn) {
    RncCoreHit(16);
    const bool separate = antiDive > 0.0f && (wheel->braking || wheel->driving);
    const float dive = wheel->braking ? antiDive : driveScale * antiDive;
    const bool vectorFirst = order == RNC_TRACTION_NORMALIZE_FIRST;
    const auto component = [&](float f, float r, float& linear, float& angular) {
        linear = vectorFirst ? r * wheel->lateral + f * wheel->forward
                             : wheel->forward * f + wheel->lateral * r;
        angular = linear;
        if (separate) angular -= vectorFirst ? wheel->forward * (f * dive) : dive * wheel->forward * f;
    };
    component(forward->x, right->x, move->x, turn->x);
    component(forward->y, right->y, move->y, turn->y);
    component(forward->z, right->z, move->z, turn->z);
    return separate;
}
