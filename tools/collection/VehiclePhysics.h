#pragma once
#include <cstdint>

namespace VehicleDynamics {
inline float Unit(float value)
{
    return value < 0.f ? 0.f : value > 1.f ? 1.f : value;
}

enum Class { Off, Super, Sports, Muscle, SUV, Luxury, Sedan, Van, Truck, Bus, Classic };
struct Response {
    float softness, roll, spin;
    bool open;
};
inline Response Dynamics(Class type)
{
    // Spring, torque reaction and wheel slip calibrated in III units.
    static constexpr Response table[] = {
        {0,0,0,false}, {.04f,.55f,.82f,false}, {.07f,.76f,.83f,false},
        {.13f,1.3f,1.f,false}, {.19f,1.f,.55f,false}, {.16f,.68f,.57f,true},
        {.12f,.85f,.63f,true}, {.17f,.96f,.56f,true}, {.13f,1.1f,.42f,true},
        {.16f,.82f,.35f,true}, {.2f,1.2f,.77f,true}
    };
    return table[type];
}
struct Tyre {
    float flat = 0, driven = 0, flame = 0, sparks = 0;
    float collapse() const { return flat * flat * (3.f - 2.f * flat); }
    float radiusLoss() const { return .26f * collapse(); }
    float grip() const { return 1.f - .34f * collapse(); }
    // Wheel meshes use unit diameter. Preserve the hub and the upper tread.
    float compression(float down, float radiusSquared) const
    {
        // Sport Rims has a textured hub quad whose transparent corners
        // extend past the tread. Moving those corners warps the entire rim.
        if(radiusSquared > .53f*.53f || down <= .37f) return 0.f;
        return .5f * radiusLoss() * Unit((down - .37f) / .13f);
    }
    int scrape(bool contact, float speed, float level, float ms)
    {
        if(!contact || speed <= .12f || flat < .92f || level <= 0.f) {
            sparks = 0;
            return 0;
        }
        const float rate = 16.f * level * Unit((speed-.12f)/.46f) * Unit((flat-.92f)/.08f);
        sparks += rate * (ms > 70.f ? 70.f : ms) * .001f;
        const int count = int(sparks);
        sparks -= count;
        return count;
    }
    bool update(bool burst, bool rolling, bool fire, float ms)
    {
        if(!burst) { *this = {}; return false; }
        flat = Unit(flat + ms / 1350.f);
        if(!fire) { driven = flame = 0; return false; }
        if(!flame) {
            driven = rolling ? driven + ms : 0;
            if(driven < 30000.f) return false;
        }
        flame += ms;
        return flame >= 5500.f;
    }
};
inline float Pitch(float gas, float brake, float speed)
{
    const float command = gas - brake;
    if(command * speed > 0 && (speed > .045f || speed < -.045f)) return 0;
    return command;
}
inline float Pressure(float base, bool broken, float level)
{
    return (broken ? .34f : 1.f) * (1.f - base * level);
}
inline float CrashGain(float speed)
{
    return .55f + 1.25f * Unit(speed / .85f);
}
inline float Burn(float engineHeat, bool inverted, float ms)
{
    return inverted && engineHeat > .55f ? ms * (.065f + .12f * engineHeat) : 0.f;
}
inline bool CloseAfterCoast(float& coast, bool moving, bool released, float ms)
{
    coast = moving && released ? coast + ms : 0;
    return coast >= 1000.f;
}
inline bool Driven(char drive, int wheel)
{
    return drive == '4' || drive == ((wheel & 1) ? 'R' : 'F');
}
inline float DamageScale(bool engine, float engineFactor, float bodyFactor)
{
    return engine ? engineFactor : bodyFactor;
}
}
