#include "Motion.h"
#include "CoreTrace.h"

namespace {
using V = RncMotionVector;
static_assert(sizeof(V) == 3 * sizeof(float));

V add(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V scale(V a, float amount) { return {a.x * amount, a.y * amount, a.z * amount}; }
V cross(V a, V b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
} // namespace

extern "C" float RncMotionGravity(float verticalSpeed, float acceleration, float step) {
    RncCoreHit(1);
    return verticalSpeed - acceleration * step;
}

extern "C" void RncMotionIntegrate(V* position, V speed, float step) {
    RncCoreHit(1);
    *position = add(*position, scale(speed, step));
}

extern "C" void RncMotionRotate(V* right, V* forward, V* up, V spin, float step, V* angularStep) {
    RncCoreHit(1);
    // The native integrator corrects orthonormality separately. This first-order
    // update must also precede any pivot correction based on the new axes.
    const V delta = scale(spin, step);
    *right = add(*right, cross(delta, *right));
    *forward = add(*forward, cross(delta, *forward));
    *up = add(*up, cross(delta, *up));
    if (angularStep) *angularStep = delta;
}

extern "C" void RncMotionImpulse(V* velocity, V impulse, float mass) {
    RncCoreHit(1);
    *velocity = add(*velocity, scale(impulse, 1.0f / mass));
}

extern "C" void RncMotionTorque(V* spin, V impulse, V point, V centre, float inertia) {
    RncCoreHit(1);
    const V lever{point.x - centre.x, point.y - centre.y, point.z - centre.z};
    *spin = add(*spin, scale(cross(lever, impulse), 1.0f / inertia));
}

extern "C" void RncMotionPointSpeed(V* result, V velocity, V spin, V slide, V twist, V radius,
                                    int angularFirst) {
    RncCoreHit(1);
    // Retain the caller's rounding order when combining angular and linear motion.
    if (angularFirst)
        *result = add(add(cross(add(spin, twist), radius), velocity), slide);
    else
        *result = add(add(velocity, slide), cross(add(twist, spin), radius));
}

extern "C" void RncMotionFriction(V* velocity, V* spin, V* slide, V* twist) {
    RncCoreHit(1);
    *velocity = add(*velocity, *slide);
    *spin = add(*spin, *twist);
    *slide = {};
    *twist = {};
}
