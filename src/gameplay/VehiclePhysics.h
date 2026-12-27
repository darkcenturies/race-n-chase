#include "RncPlugin.h"
#pragma once
#include <cstdint>

namespace VehicleDynamics {
inline float Unit(float value)
{
    static const auto policy = RncPlugin::resolve<float(*)(float)>("VehicleDynamics","RncUnit");
    if (!policy) return {};
    return policy(value);
}

enum Class { Off, Super, Sports, Muscle, SUV, Luxury, Sedan, Van, Truck, Bus, Classic };
struct Response {
    float softness, roll, spin;
    bool open;
};
inline Response Dynamics(Class type)
{
    static const auto policy = RncPlugin::resolve<Response(*)(Class)>("VehicleDynamics","RncDynamics");
    if (!policy) return {};
    return policy(type);
}
struct Tyre {
    float flat = 0, driven = 0, flame = 0, sparks = 0;
    float collapse() const {
        using Function = float(*)(const Tyre&);
        static auto policy = RncPlugin::resolve<Function>("VehicleDynamics","RncTyre_collapse");
        return policy ? policy(*this) : float();
    }
    float radiusLoss() const {
        using Function = float(*)(const Tyre&);
        static auto policy = RncPlugin::resolve<Function>("VehicleDynamics","RncTyre_radiusLoss");
        return policy ? policy(*this) : float();
    }
    float grip() const {
        using Function = float(*)(const Tyre&);
        static auto policy = RncPlugin::resolve<Function>("VehicleDynamics","RncTyre_grip");
        return policy ? policy(*this) : float();
    }
    // Wheel meshes use unit diameter. Preserve the hub and the upper tread.
    float compression(float down, float radiusSquared) const {
        using Function = float(*)(const Tyre&, float, float);
        static auto policy = RncPlugin::resolve<Function>("VehicleDynamics","RncTyre_compression");
        return policy ? policy(*this, down, radiusSquared) : float();
    }
    int scrape(bool contact, float speed, float level, float ms) {
        using Function = int(*)(Tyre&, bool, float, float, float);
        static auto policy = RncPlugin::resolve<Function>("VehicleDynamics","RncTyre_scrape");
        return policy ? policy(*this, contact, speed, level, ms) : int();
    }
    bool update(bool burst, bool rolling, bool fire, float ms) {
        using Function = bool(*)(Tyre&, bool, bool, bool, float);
        static auto policy = RncPlugin::resolve<Function>("VehicleDynamics","RncTyre_update");
        return policy ? policy(*this, burst, rolling, fire, ms) : bool();
    }
};
inline float Pitch(float gas, float brake, float speed)
{
    static const auto policy = RncPlugin::resolve<float(*)(float, float, float)>("VehicleDynamics","RncPitch");
    if (!policy) return {};
    return policy(gas, brake, speed);
}
inline float Pressure(float base, bool broken, float level)
{
    static const auto policy = RncPlugin::resolve<float(*)(float, bool, float)>("VehicleDynamics","RncPressure");
    if (!policy) return {};
    return policy(base, broken, level);
}
inline float CrashGain(float speed)
{
    static const auto policy = RncPlugin::resolve<float(*)(float)>("VehicleDynamics","RncCrashGain");
    if (!policy) return {};
    return policy(speed);
}
inline float Burn(float engineHeat, bool inverted, float ms)
{
    static const auto policy = RncPlugin::resolve<float(*)(float, bool, float)>("VehicleDynamics","RncBurn");
    if (!policy) return {};
    return policy(engineHeat, inverted, ms);
}
inline bool CloseAfterCoast(float& coast, bool moving, bool released, float ms)
{
    static const auto policy = RncPlugin::resolve<bool(*)(float&, bool, bool, float)>("VehicleDynamics","RncCloseAfterCoast");
    if (!policy) return {};
    return policy(coast, moving, released, ms);
}
inline bool Driven(char drive, int wheel)
{
    static const auto policy = RncPlugin::resolve<bool(*)(char, int)>("VehicleDynamics","RncDriven");
    if (!policy) return {};
    return policy(drive, wheel);
}
inline float DamageScale(bool engine, float engineFactor, float bodyFactor)
{
    static const auto policy = RncPlugin::resolve<float(*)(bool, float, float)>("VehicleDynamics","RncDamageScale");
    if (!policy) return {};
    return policy(engine, engineFactor, bodyFactor);
}
}
