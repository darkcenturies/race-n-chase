#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Arithmetic order is part of the handling model. Tuning values, heavy-body
// modifiers, force direction and contact constraints come from the caller.
enum { RNC_SPRING_GRAVITY, RNC_SPRING_COMPRESSION, RNC_SPRING_NORMAL };
float RncVehicleSpring(int order, float step, float compression, float mass, float strength,
                       float bias, float scale, float multiplier);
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

#ifdef __cplusplus
}
#endif
