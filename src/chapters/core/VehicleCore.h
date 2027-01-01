#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Arithmetic order is part of the handling model. Tuning values, heavy-body
// modifiers, force direction and contact constraints come from the caller.
enum { RNC_SPRING_GRAVITY, RNC_SPRING_COMPRESSION, RNC_SPRING_NORMAL };
// Leave the caller's impulse untouched while the spring is extended.
int RncVehicleSpring(int order, float step, float maxStep, float ratio, float mass, float strength,
                     float bias, float scale, float multiplier, float weight, float* impulse);
float RncVehicleDamping(float surfaceSpeed, float currentSpeed, float damping, float step,
                        float mass, float inertia, float radiusSquared, float gain, float weight,
                        int averageFirst);
float RncVehicleDampingLimited(float surfaceSpeed, float currentSpeed, float damping, float step,
                               float weight, float frameLimit, float effectiveMass, float forceLimit);

typedef struct RncVehicleRatio {
    float maximum, up, down;
} RncVehicleRatio;

enum { RNC_RATIO_UNIFORM, RNC_RATIO_STEP, RNC_RATIO_FRACTION };
void RncVehicleGearTable(RncVehicleRatio* gears, int slots, int count, float maximum,
                         float reverse, float crossover, float up, float down,
                         int spacing, float firstExtra);
int RncVehicleGear(float speed, int gear, float up, float down, int ceiling);
int RncVehicleShift(float speed, int gear, float up, float down, float throttle);
float RncVehicleDrive(float speed, float maximum, float speedFactor, float engine,
                      float torqueFactor, float boost, float throttle, float step);
float RncVehicleDriveScaled(float engine, float step, float scale, float torqueFactor,
                            float throttle, float boost, float nitro, int boostFirst);

// Wheel travel is stored in collision-line space and spring space.
float RncVehicleRadius(float suspension, float line);
float RncVehicleTravel(float ratio, float radius, int inverse);
float RncVehicleBrake(float pedal, float deceleration, float step);
enum { RNC_BIAS_FRONT, RNC_BIAS_REAR, RNC_BIAS_COMPLEMENT, RNC_BIAS_SCALED_COMPLEMENT };
float RncVehicleBias(int neutral, float value, float scale, int mode);

enum { RNC_TORQUE_STEPPED, RNC_TORQUE_SQUARED, RNC_TORQUE_WEIGHTED };
typedef struct RncGearCurve {
    int mode;
    float reverse, first, second, normal;
    float firstWithSecond, speedGain;
} RncGearCurve;

void RncVehicleTorque(const RncGearCurve* curve, int gear, int count,
                      int firstBoost, int secondBoost, float* speedFactor, float* torque);

typedef struct RncEngineInput {
    float speed, maximum, up, down, crossover;
    float throttle, step, inertia, freeAcceleration;
    float floorForce, inertiaScale, frameScale, keep;
    int gear, count, grounded, timeScaled;
} RncEngineInput;
float RncVehicleInertia(const RncEngineInput* input, float acceleration, float* revs, float* force);
float RncVehicleLimiter(float acceleration, float speed, float maximum, float boost, float range);

#ifdef __cplusplus
}
#endif
