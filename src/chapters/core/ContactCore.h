#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Supply effective masses at the contact point, including any native weighting.
float RncContactSpeed(float massA, float speedA, float massB, float speedB);
enum { RNC_CONTACT_SUM, RNC_CONTACT_MEAN };
float RncContactRebound(float center, float speed, float elasticity, int form);
void RncContactFriction(float center, float massA, float speedA, float massB, float speedB,
                        float limit, int limitSecond, float* impulseA, float* impulseB);

float RncContactSlipSquared(float lateral, float forward);
enum { RNC_TRACTION_LOSS_FIRST, RNC_TRACTION_NORMALIZE_FIRST };
void RncContactTraction(float* lateral, float* forward, float adhesion,
                        float loss, float magnitude, int order);

float RncContactImpulse(float after, float before, float mass, int opposing);
float RncContactSurface(float speed, float weight, float limit);

enum { RNC_WHEEL_ROLLING, RNC_WHEEL_LOCKED, RNC_WHEEL_SPINNING, RNC_WHEEL_SKIDDING };
enum { RNC_SPIN_SPEED, RNC_SPIN_FORCE };

// The native binding supplies projected velocities, the original contact count,
// wall/burnout shares, damage kick and handling values. No wheel history is
// retained here; each adapter owns its original lifetime and reset policy.
typedef struct RncWheelInput {
    float speed, sideSpeed, thrust, brake;
    float adhesion, step, tractionLoss, sideGrip;
    float forwardShare, sideShare, kick;
    float lockSpeed, spinThreshold, spinLoss;
    int contacts, damaged, reducedGrip, alreadySkidding, spinning;
    int spinTest, order, repeatSpinLoss;
} RncWheelInput;

typedef struct RncWheelForces {
    float forward, lateral, grip;
    int braking, driving, reversing, state;
} RncWheelForces;

// Returns nonzero only when rolling resistance is needed.
int RncContactWheel(const RncWheelInput* input, RncWheelForces* wheel);
void RncContactBrake(const RncWheelInput* input, float resistance, RncWheelForces* wheel);
int RncContactSkid(const RncWheelInput* input, RncWheelForces* wheel, float squared,
                   float* loss, float* lateralScale);
typedef struct RncContactVector {
    float x, y, z;
} RncContactVector;

// The direction of the turn impulse can differ under braking or power.
int RncContactAxes(const RncWheelForces* wheel, const RncContactVector* forward,
                   const RncContactVector* right, float antiDive, float driveScale, int order,
                   RncContactVector* move, RncContactVector* turn);
void RncContactForces(float speed, float turnSpeed, float mass, float turnMass, float armSquared,
                      float* impulse, float* turnImpulse);

#ifdef __cplusplus
}

// Avoid aliasing the native vector layout across compiler boundaries.
template<class V>
inline bool RncWheelAxes(const RncWheelForces& wheel, const V& forward, const V& right,
                         float antiDive, float driveScale, int order, V& move, V& turn) {
    const RncContactVector f = {forward.x, forward.y, forward.z};
    const RncContactVector r = {right.x, right.y, right.z};
    RncContactVector m, t;
    const int separate = RncContactAxes(&wheel, &f, &r, antiDive, driveScale, order, &m, &t);
    move.x = m.x;
    move.y = m.y;
    move.z = m.z;
    turn.x = t.x;
    turn.y = t.y;
    turn.z = t.z;
    return separate != 0;
}

// Keep each port's root operation and its conditional rolling resistance.
inline void RncResolveWheel(const RncWheelInput& input, RncWheelForces& wheel, float coast,
                            float (*root)(float)) {
    if (!wheel.driving && input.speed != 0.0f)
        RncContactBrake(&input, wheel.braking ? input.brake : coast, &wheel);
    const float squared = RncContactSlipSquared(wheel.lateral, wheel.forward);
    float loss, side;
    if (RncContactSkid(&input, &wheel, squared, &loss, &side))
        RncContactTraction(&wheel.lateral, &wheel.forward, wheel.grip, loss, root(squared), input.order);
    if (side != 1.0f) wheel.lateral *= side;
}
#endif
