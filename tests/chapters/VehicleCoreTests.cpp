#include "VehicleCore.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

namespace {
void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "Vehicle test failed: %s\n", message);
        std::exit(1);
    }
}

void transmission(float maximum, int count) {
    for (int spacing : {RNC_RATIO_UNIFORM, RNC_RATIO_STEP, RNC_RATIO_FRACTION}) {
        RncVehicleRatio gears[6]{};
        RncVehicleGearTable(gears, 6, count, maximum, -0.5f, -0.01f, 0.6667f, 0.42f, spacing, 0.5f);
        require(gears[0].maximum == -0.5f && gears[0].up == -0.01f && gears[0].down == -0.5f &&
                gears[1].down == gears[0].up, "reverse crossover");
        float last = 0.f;
        const float fraction = 1.f / count;
        const float first = 0.5f * maximum / count;
        const float shift = 0.5f * maximum * fraction;
        for (int i = 1; i <= count; ++i) {
            float target = float(i) / count * maximum;
            if (spacing == RNC_RATIO_STEP) target = first + i * ((maximum - first) / count);
            if (spacing == RNC_RATIO_FRACTION) target = i * (maximum - shift) * fraction + shift;
            require(gears[i].maximum == target, "gear maximum");
            if (i < count) {
                require(gears[i+1].down == (target - last) * 0.42f + last, "downshift speed");
                require(gears[i].up == (target - last) * 0.6667f + last, "upshift speed");
            } else require(gears[i].up == maximum, "top speed");
            last = target;
        }
    }
}

void suspension(float a, float b, float step, float mass, float strength, float bias, float weight) {
    const float compression = 1.0f - bias;
    require(RncVehicleSpring(RNC_SPRING_GRAVITY, step, compression, mass, strength, bias, -0.008f, 2.f) ==
            -0.008f * mass * step * strength * compression * bias * 2.f, "axial spring");
    require(RncVehicleSpring(RNC_SPRING_COMPRESSION, step, compression, mass, strength, bias, 0.016f, 1.f) ==
            step * (compression * mass * strength * 0.016f) * bias, "compression spring");
    require(RncVehicleSpring(RNC_SPRING_NORMAL, step, compression, mass, strength, bias, 0.016f, 1.f) ==
            step * mass * compression * strength * bias * 0.016f, "normal spring");

    const float inertia = strength * mass;
    const float radius = a * a;
    for (int averageFirst : {0, 1}) {
        float magnitude = averageFirst ? (step * mass) * ((a + b) * 0.5f) * strength * -0.53f
                                       : -strength * (a + b) / 2.f * mass * step * 0.53f;
        magnitude *= weight;
        float limit = (std::min)(inertia / ((radius + 1.f) * 2.f * mass), 1.f);
        const float ratio = std::fabs(magnitude / (b * mass));
        if (ratio > limit) magnitude *= limit / ratio;
        require(RncVehicleDamping(a,b,strength,step,mass,inertia,radius,0.53f,weight,averageFirst) ==
                magnitude, "inertia-limited damping");
    }

    float change = -a * std::clamp(strength * step * weight, -0.25f, 0.25f);
    if (change > 0 && change+b > 0) change = b < 0 ? -b : 0.f;
    else if (change < 0 && change+b < 0) change = b > 0 ? -b : 0.f;
    require(RncVehicleDampingLimited(a,b,strength,step,weight,0.25f,mass,bias) ==
            (std::min)(change * mass,bias), "force-limited damping");
}
} // namespace

int main() {
    require(RncVehicleGear(2, 5, 1, 0, -1) == 6 && RncVehicleGear(2, 5, 1, 0, 5) == 5,
            "original top-gear policies");
    require(RncVehicleGear(-2, 0, 0, -1, 5) == 0 && RncVehicleGear(1, 1, 1, 0, 5) == 1,
            "reverse and threshold boundaries");
    require(RncVehicleShift(0,0,-0.01f,-1,0) == 0 && RncVehicleShift(0,0,-0.01f,-1,1) == 1 &&
            RncVehicleShift(-1,1,1,-0.01f,0) == 0 && RncVehicleShift(-1,1,1,-0.01f,-1) == -1,
            "pedal direction at crossover");
    std::mt19937 rng{0x18a761u};
    std::uniform_real_distribution<float> d(-2.0f,2.0f), unit(0.01f,0.99f);
    for (int i = 0; i < 20000; ++i) {
        const float a = d(rng), b = d(rng), dt = unit(rng)*3.f, mass = unit(rng)*5000.f;
        const float strength = unit(rng), bias = unit(rng), boost = unit(rng)+1.f;
        transmission(boost, i%5 + 1);
        suspension(a, b, dt, mass, strength, bias, i%2 ? 1.f : 2.f);
        float target = bias * strength * boost;
        float accel = (target - a) * (dt * strength) / std::fabs(target);
        require(RncVehicleDrive(a,bias,strength,dt,strength,boost,b,dt) ==
                (std::fabs(a) < bias * boost ? b * accel * dt : 0.f), "target velocity");
        require(RncVehicleDriveScaled(bias,dt,0.4f,strength,b,boost,dt,0) ==
                bias * dt * 0.4f * strength * b * boost * dt, "scaled drive");
        require(RncVehicleDriveScaled(bias,dt,0.4f,strength,b,boost,dt,1) ==
                boost * bias * strength * dt * 0.4f * b * dt, "boost-first drive");
    }
    std::puts("Vehicle: 20000 suspension and transmission comparisons passed");
}
