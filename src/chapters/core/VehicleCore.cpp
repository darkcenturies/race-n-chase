#include "VehicleCore.h"
#include "CoreTrace.h"
#include <cmath>

extern "C" int RncVehicleSpring(int order, float step, float maxStep, float ratio, float mass,
                                float strength, float bias, float scale, float multiplier,
                                float weight, float* impulse) {
    RncCoreHit(14);
    const float compression = 1.0f - ratio;
    if (order == RNC_SPRING_GRAVITY ? !(compression > 0.0f) : compression <= 0.0f) return 0;
    step = step < maxStep ? step : maxStep;
    if (order == RNC_SPRING_COMPRESSION)
        *impulse = step * (compression * mass * strength * scale) * bias;
    else if (order == RNC_SPRING_NORMAL)
        *impulse = step * mass * compression * strength * bias * scale;
    else
        *impulse = scale * mass * step * strength * compression * bias * multiplier;
    *impulse *= weight;
    return 1;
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

extern "C" float RncVehicleRadius(float suspension, float line) {
    RncCoreHit(14);
    return 1.0f - suspension / line;
}

extern "C" float RncVehicleTravel(float ratio, float radius, int inverse) {
    RncCoreHit(14);
    if (inverse) return radius + (1.0f - radius) * ratio;
    return (ratio - radius) / (1.0f - radius);
}

extern "C" float RncVehicleBrake(float pedal, float deceleration, float step) {
    RncCoreHit(14);
    return pedal * deceleration * step;
}

extern "C" float RncVehicleBias(int neutral, float value, float scale, int mode) {
    RncCoreHit(14);
    if (neutral) return 1.0f;
    if (mode == RNC_BIAS_FRONT) return scale * value;
    if (mode == RNC_BIAS_REAR) return scale * (1.0f - value);
    if (mode == RNC_BIAS_SCALED_COMPLEMENT) return scale - scale * value;
    // Some native rear bias inputs are already scaled, others are raw.
    return scale - value;
}

extern "C" void RncVehicleTorque(const RncGearCurve* curve, int gear, int count,
                                 int firstBoost, int secondBoost, float* speedFactor, float* torque) {
    RncCoreHit(14);
    *speedFactor = 1.0f;
    *torque = 1.0f;
    if (curve->mode == RNC_TORQUE_STEPPED) {
        if (gear < 1) {
            *speedFactor = -1.0f;
            if (secondBoost) *torque = curve->reverse;
        } else if (count != 1) {
            // The older curve deliberately uses an integer quotient.
            const float f = 1.0f - float((gear - 1) / (count - 1));
            *speedFactor = curve->speedGain * (f * f) + 1.0f;
            if (gear == 1 && firstBoost) *torque = curve->first;
            else if (gear == 1 && secondBoost) *torque = curve->firstWithSecond;
            else if (gear == 2 && secondBoost) *torque = curve->second;
        }
    } else if (count != 1) {
        if (gear < 1) *torque = curve->reverse;
        else {
            const float fraction = (gear - 1.0f) / (count - 1.0f);
            const float gain = firstBoost ? curve->first : secondBoost ? curve->second : curve->normal;
            if (curve->mode == RNC_TORQUE_WEIGHTED) {
                const float f = float(1.0 - fraction);
                *torque = 1.0f + gain * f * f;
            } else {
                const float f = 1.0f - fraction;
                *torque = (f * f) * gain + 1.0f;
            }
        }
    }
}

extern "C" float RncVehicleInertia(const RncEngineInput* input, float acceleration,
                                   float* revs, float* force) {
    RncCoreHit(14);
    const auto& in = *input;
    if (!in.grounded) {
        const float delta = in.timeScaled
            ? std::fabs(in.throttle) / in.inertia * in.step * in.freeAcceleration
            : in.freeAcceleration * in.step * std::fabs(in.throttle) / in.inertia;
        const float value = *revs + delta;
        *revs = value > 1.0f ? 1.0f : value;
        *force = in.floorForce;
        return acceleration;
    }
    float next;
    if (in.gear < 2) {
        const float offset = (in.maximum / in.count) * (1.0f - in.crossover);
        next = in.gear == 0 ? (offset - in.speed) / (offset - in.down)
                            : (offset + in.speed) / (offset + in.up);
    } else {
        next = (in.speed - in.down) / (in.up - in.down);
    }
    float delta = next - *revs;
    if (in.timeScaled) delta *= in.frameScale / in.step;
    delta *= in.inertiaScale;
    float target = 1.0f - delta * in.inertia;
    if (target > 1.0f) target = 1.0f;
    if (target < in.floorForce) target = in.floorForce;
    *force = (1.0f - in.keep) * target + in.keep * *force;
    *revs = next;
    return acceleration * *force;
}

extern "C" float RncVehicleLimiter(float acceleration, float speed, float maximum, float boost, float range) {
    RncCoreHit(14);
    const float target = maximum * boost;
    if ((maximum < 0.0f && speed < target) || (maximum > 0.0f && speed > target)) {
        const float over = std::fabs(speed - target) / range;
        acceleration *= 1.0f - (over > 1.0f ? 1.0f : over);
    }
    return acceleration;
}
