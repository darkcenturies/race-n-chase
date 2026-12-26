#pragma once
#include <cstdint>

namespace VehicleDynamics {
struct Tune {
    unsigned crankMs;
    float launch;
    float stall;
};

inline float Unit(float value)
{
    return value < 0.f ? 0.f : value > 1.f ? 1.f : value;
}

// SA's ordinary entry path, with independent uniform draws in [0,1].
// The fixed engagement delay is outside the cap on crank time.
inline unsigned Delay(unsigned base, float health, float first, float second)
{
    float ms = .75f * base * (1.f + .8f * first);
    ms += 650.f * Unit((1000.f - health) / 250.f);
    ms += (1000.f + 500.f * second) * Unit((750.f - health) / 500.f);
    return 300u + unsigned(ms > 3500.f ? 3500.f : ms);
}

struct Starter {
    uint32_t began = 0, duration = 0;
    bool running(uint32_t now) const { return uint32_t(now - began) < duration; }
};

inline float Launch(float initial, float speed)
{
    const float t = speed >= .14f ? 1.f : speed / .14f;
    return initial + (1.f - initial) * t * t * (3.f - 2.f * t);
}

inline bool Severe(float impulse, float mass, float threshold)
{
    return mass > 0 && impulse > mass * threshold;
}
}
class CVehicle;
class CEntity;
class CVector;
namespace VehicleDynamics {
void Enter(CVehicle*);
void Leave(CVehicle*);
void Reset(CEntity*);
void Toggle(bool);
bool HandlesGlass(CEntity*);
bool Shot(CEntity*, const CVector&, const CVector&);
}
