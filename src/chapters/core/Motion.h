#pragma once

// A detached vector, never an alias into a game's matrix or entity.
typedef struct RncMotionVector {
    float x, y, z;
} RncMotionVector;

#ifdef __cplusplus
extern "C" {
#endif

float RncMotionGravity(float verticalSpeed, float acceleration, float step);
void RncMotionIntegrate(RncMotionVector* position, RncMotionVector speed, float step);
void RncMotionRotate(RncMotionVector* right, RncMotionVector* forward, RncMotionVector* up,
                     RncMotionVector spin, float step, RncMotionVector* angularStep);
void RncMotionImpulse(RncMotionVector* velocity, RncMotionVector impulse, float mass);
void RncMotionTorque(RncMotionVector* spin, RncMotionVector impulse, RncMotionVector point,
                     RncMotionVector centre, float inertia);
void RncMotionPointSpeed(RncMotionVector* result, RncMotionVector velocity, RncMotionVector spin,
                         RncMotionVector slide, RncMotionVector twist, RncMotionVector radius,
                         int angularFirst);
void RncMotionFriction(RncMotionVector* velocity, RncMotionVector* spin,
                       RncMotionVector* slide, RncMotionVector* twist);

#ifdef __cplusplus
}
#endif
