#pragma once
#include "VehiclePhysics.h"

namespace VehicleDynamics {
struct Tune {
    unsigned crankMs;
    float launch;
    float stall;
};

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
class CPed;
struct CColPoint;
struct CColModel;
class CEntity;
class CVector;
namespace VehicleDynamics {
struct Mix {
    int cue = -1;
    float pitch = 1, starter = 0, load = 0, impact = 0;
    float roll = 0, rate = 1, metal = 0;
};
Mix Audio(CVehicle*);
bool Starting(CVehicle*);
bool FlatAudio(CVehicle*);
void Enter(CVehicle*);
void Wheel(CVehicle&, int wheel, float& thrust, float& brake, float& grip, uint16_t& status);
void Hit(CVehicle&, const CVector& point, float& damage, bool bullet);
float Sound(CEntity*, CEntity*, float power);
bool Breakable(CEntity*, CEntity*);
bool OverHood(CVehicle*, const CVector& delta);
bool WaitForDoor(CVehicle*,bool);
bool DemoTyres();
CVector HitPoint(CEntity*, const CVector&);
bool SkipClose(CVehicle*, CPed*);
bool BeginEscape(CVehicle*, CPed*);
bool Escape(CVehicle*, CPed*, float t);
bool FinishEscape(CVehicle*, CPed*);
void Jolt(CVehicle*, CPed*, CVector&);
int PanelContacts(CEntity*, CEntity*, CColModel&, CColPoint*, int, bool);
void Leave(CVehicle*);
void Reset(CEntity*);
void Toggle(bool);
bool HandlesGlass(CEntity*);
bool Shot(CEntity*, const CVector&, const CVector&);
}
