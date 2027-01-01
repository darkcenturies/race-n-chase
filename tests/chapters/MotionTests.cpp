#include "Motion.h"
#include <cstdio>
#include <cstdlib>
#include <random>

namespace {
using V = RncMotionVector;

void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "Motion test failed: %s\n", message);
        std::exit(1);
    }
}

bool same(V a, V b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

// Independent vector notation matching the original physical integrators.
V operator+(V a, V b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
V operator-(V a, V b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
V operator*(V a, float b) { return {a.x*b, a.y*b, a.z*b}; }
V cross(V a, V b) {
    return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}

void compare() {
    std::mt19937 rng{0x9ca57e};
    std::uniform_real_distribution<float> d(-10.f, 10.f), positive(.001f, 50.f);
    auto vector = [&]() -> V { return {d(rng), d(rng), d(rng)}; };
    for (unsigned i = 0; i < 20000; ++i) {
        const V v = vector(), spin = vector(), friction = vector(), twist = vector();
        const V offset = vector(), com = vector(), force = vector();
        const float mass = positive(rng), inertia = positive(rng), gravity = d(rng);
        const float dt = i % 2 ? d(rng) : 0.f;
        V actual{};
        RncMotionPointSpeed(&actual, v, spin, friction, twist, offset, 0);
        require(same(actual, v + friction + cross(twist + spin, offset)), "point velocity");
        RncMotionPointSpeed(&actual, v, spin, friction, twist, offset - com, 1);
        require(same(actual, cross(spin + twist, offset - com) + v + friction), "COM point velocity");
        actual = v;
        RncMotionImpulse(&actual, force, mass);
        require(same(actual, v + force * (1.f/mass)), "linear impulse");
        actual = spin;
        RncMotionTorque(&actual, force, offset, com, inertia);
        require(same(actual, spin + cross(offset - com, force) * (1.f/inertia)), "torque");
        RncMotionTorque(&actual, force, com, com, inertia);
        require(same(actual, spin + cross(offset - com, force) * (1.f/inertia)), "zero lever arm");

        require(RncMotionGravity(v.z, gravity, dt) == v.z - gravity * dt, "gravity");
        actual = offset;
        RncMotionIntegrate(&actual, v, dt);
        require(same(actual, offset + v * dt), "translation");
        const V r = vector(), f = vector(), u = vector(), delta = spin * dt;
        V right = r, forward = f, up = u;
        RncMotionRotate(&right, &forward, &up, spin, dt, &actual);
        require(same(actual, delta) && same(right, r + cross(delta,r)) &&
                same(forward, f + cross(delta,f)) && same(up, u + cross(delta,u)), "basis update");
        V speed = v, angular = spin, slide = friction, rotation = twist;
        RncMotionFriction(&speed, &angular, &slide, &rotation);
        require(same(speed, v + friction) && same(angular, spin + twist) &&
                same(slide, {}) && same(rotation, {}), "consume friction");
        RncMotionFriction(&speed, &angular, &slide, &rotation);
        require(same(speed, v + friction) && same(angular, spin + twist), "no repeated friction");
    }
}
} // namespace

int main() {
    compare();
    std::puts("Motion: 20000 rigid body comparisons passed");
}
