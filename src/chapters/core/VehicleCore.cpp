#include "VehicleCore.h"
#include "CoreTrace.h"
#include <cmath>

extern "C" float RncVehicleSpring(int order, float step, float compression, float mass,
                                   float strength, float bias, float scale, float multiplier) {
    RncCoreHit(14);
    if (order == RNC_SPRING_COMPRESSION)
        return step * (compression * mass * strength * scale) * bias;
    if (order == RNC_SPRING_NORMAL)
        return step * mass * compression * strength * bias * scale;
    return scale * mass * step * strength * compression * bias * multiplier;
}

extern "C" float RncVehicleDamping(float surfaceSpeed, float currentSpeed, float damping, float step,
                                    float mass, float inertia, float radiusSquared, float gain, float weight,
                                    int averageFirst) {
    RncCoreHit(14);
    const float sum = surfaceSpeed + currentSpeed;
    float impulse = averageFirst ? (step * mass) * (sum * 0.5f) * damping * -gain
                                 : -damping * sum / 2.0f * mass * step * gain;
    impulse *= weight;
    const float denominator = averageFirst ? (radiusSquared + 1.0f) * mass * 2.0f
                                           : (radiusSquared + 1.0f) * 2.0f * mass;
    float limit = inertia / denominator;
    if (limit > 1.0f) limit = 1.0f;
    const float ratio = std::fabs(impulse / (currentSpeed * mass));
    if (ratio > limit) impulse *= limit / ratio;
    return impulse;
}

extern "C" float RncVehicleDampingLimited(float surfaceSpeed, float currentSpeed, float damping,
                                           float step, float weight, float frameLimit,
                                           float effectiveMass, float forceLimit) {
    RncCoreHit(14);
    float amount = damping * step * weight;
    if (amount > frameLimit) amount = frameLimit;
    else if (amount < -frameLimit) amount = -frameLimit;

    // Damping may arrest the contact's motion but may not reverse it.
    float change = -surfaceSpeed * amount;
    if (change > 0.0f && currentSpeed + change > 0.0f)
        change = currentSpeed < 0.0f ? -currentSpeed : 0.0f;
    else if (change < 0.0f && currentSpeed + change < 0.0f)
        change = currentSpeed > 0.0f ? -currentSpeed : 0.0f;
    const float impulse = change * effectiveMass;
    // The original force cap is one-sided.
    return impulse > forceLimit ? forceLimit : impulse;
}

extern "C" void RncVehicleGearTable(RncVehicleRatio* gears, int slots, int count, float maximum,
                                     float reverse, float crossover, float up, float down,
                                     int spacing, float firstExtra) {
    RncCoreHit(14);
    for (int i = 0; i < slots; ++i) gears[i] = {};
    if (slots < 2 || count >= slots) return;
    if (count < 1) {
        gears[0] = {reverse, crossover, reverse};
        gears[1].down = crossover;
        return;
    }
    const float fraction = 1.0f / float(count);
    const float base = spacing == RNC_RATIO_STEP ? firstExtra * maximum / float(count)
                                                  : firstExtra * maximum * fraction;
    const float span = maximum - base;
    const float step = span / float(count);
    for (int i = 1; i <= count; ++i) {
        auto& current = gears[i];
        if (spacing == RNC_RATIO_STEP) current.maximum = base + float(i) * step;
        else if (spacing == RNC_RATIO_FRACTION) current.maximum = float(i) * span * fraction + base;
        else current.maximum = float(i) / float(count) * maximum;
        const float previous = gears[i-1].maximum;
        const float delta = current.maximum - previous;
        if (i == count) current.up = maximum;
        else {
            current.up = previous + delta * up;
            gears[i+1].down = previous + delta * down;
        }
    }
    // Reverse is set last: first gear is interpolated from rest.
    gears[0] = {reverse, crossover, reverse};
    gears[1].down = crossover;
}

extern "C" int RncVehicleGear(float speed, int gear, float up, float down, int ceiling) {
    RncCoreHit(14);
    if (speed > up) return ceiling >= 0 && gear + 1 > ceiling ? ceiling : gear + 1;
    if (speed < down && gear > 0) return gear - 1;
    return gear;
}

extern "C" int RncVehicleShift(float speed, int gear, float up, float down, float throttle) {
    RncCoreHit(14);
    // Crossing between reverse and first requires matching pedal input.
    if (speed > up) return gear || throttle > 0.0f ? 1 : 0;
    if (speed < down && gear > 0 && (gear != 1 || throttle < 0.0f)) return -1;
    return 0;
}

extern "C" float RncVehicleDrive(float speed, float maximum, float speedFactor, float engine,
                                  float torqueFactor, float boost, float throttle, float step) {
    RncCoreHit(14);
    const float target = maximum * speedFactor * boost;
    const float acceleration = (target - speed) * (engine * torqueFactor) / std::fabs(target);
    return std::fabs(speed) < std::fabs(maximum * boost) ? throttle * acceleration * step : 0.0f;
}

extern "C" float RncVehicleDriveScaled(float engine, float step, float scale, float torqueFactor,
                                        float throttle, float boost, float nitro, int boostFirst) {
    RncCoreHit(14);
    if (boostFirst) return boost * engine * torqueFactor * nitro * scale * throttle * step;
    return engine * step * scale * torqueFactor * throttle * boost * nitro;
}
