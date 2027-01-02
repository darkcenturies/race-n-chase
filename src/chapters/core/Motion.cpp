#include "Motion.h"
#include <cmath>
#include "CoreTrace.h"

namespace {
using V = RncMotionVector;
static_assert(sizeof(V) == 3 * sizeof(float));

V add(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V scale(V a, float amount) { return {a.x * amount, a.y * amount, a.z * amount}; }
V cross(V a, V b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
float dot(V a, V b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
bool finitePoint(V a) {
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z);
}

// Reciprocal basis also handles nonuniform scale, rotation and mirrored frames.
// Subtract translation first to avoid cancellation at distant world coordinates.
bool relative(V world, const RncMotionFrame& f, V& local) {
    const V c = cross(f.forward, f.up);
    const float det = dot(f.right, c);
    if (!(std::abs(det) > 1e-8f)) return false;
    const V delta = {world.x - f.position.x, world.y - f.position.y, world.z - f.position.z};
    local = scale({dot(delta, c), dot(delta, cross(f.up, f.right)),
                   dot(delta, cross(f.right, f.forward))}, 1.0f / det);
    return finitePoint(local);
}
} // namespace

extern "C" int RncMotionAttached(V* result, V from, V to, const RncMotionFrame* last,
                                 const RncMotionFrame* next, const RncMotionFrame* displayed,
                                 float alpha) {
    if (!result || !last || !next || !displayed || !(alpha >= 0 && alpha <= 1)) return 0;
    if (alpha == 0 || alpha == 1) {
        const V endpoint = alpha == 0 ? from : to;
        if (!finitePoint(endpoint)) return 0;
        *result = endpoint;
        return 1;
    }
    V a, b;
    if (!relative(from, *last, a) || !relative(to, *next, b)) return 0;
    const V local = add(scale(a, 1.0f - alpha), scale(b, alpha));
    const V point = add(displayed->position, add(scale(displayed->right, local.x),
                        add(scale(displayed->forward, local.y), scale(displayed->up, local.z))));
    if (!finitePoint(point)) return 0;
    *result = point;
    return 1;
}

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
