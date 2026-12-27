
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

namespace VehicleDynamics {
extern "C" __declspec(dllexport) float RncUnit(float value) { return Unit(value); }
extern "C" __declspec(dllexport) Response RncDynamics(Class type) { return Dynamics(type); }
extern "C" __declspec(dllexport) float RncPitch(float gas, float brake, float speed) { return Pitch(gas, brake, speed); }
extern "C" __declspec(dllexport) float RncPressure(float base, bool broken, float level) { return Pressure(base, broken, level); }
extern "C" __declspec(dllexport) float RncCrashGain(float speed) { return CrashGain(speed); }
extern "C" __declspec(dllexport) float RncBurn(float engineHeat, bool inverted, float ms) { return Burn(engineHeat, inverted, ms); }
extern "C" __declspec(dllexport) bool RncCloseAfterCoast(float& coast, bool moving, bool released, float ms) { return CloseAfterCoast(coast, moving, released, ms); }
extern "C" __declspec(dllexport) bool RncDriven(char drive, int wheel) { return Driven(drive, wheel); }
extern "C" __declspec(dllexport) float RncDamageScale(bool engine, float engineFactor, float bodyFactor) { return DamageScale(engine, engineFactor, bodyFactor); }
RNC_EXPORT float RncTyre_collapse(const Tyre& tyre) { return tyre.collapse(); }
RNC_EXPORT float RncTyre_radiusLoss(const Tyre& tyre) { return tyre.radiusLoss(); }
RNC_EXPORT float RncTyre_grip(const Tyre& tyre) { return tyre.grip(); }
RNC_EXPORT float RncTyre_compression(const Tyre& tyre, float down, float radiusSquared) { return tyre.compression(down, radiusSquared); }
RNC_EXPORT int RncTyre_scrape(Tyre& tyre, bool contact, float speed, float level, float ms) { return tyre.scrape(contact, speed, level, ms); }
RNC_EXPORT bool RncTyre_update(Tyre& tyre, bool burst, bool rolling, bool fire, float ms) { return tyre.update(burst, rolling, fire, ms); }
}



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

namespace VehicleDynamics {
extern "C" __declspec(dllexport) unsigned RncDelay(unsigned base, float health, float first, float second) { return Delay(base, health, first, second); }
extern "C" __declspec(dllexport) float RncLaunch(float initial, float speed) { return Launch(initial, speed); }
extern "C" __declspec(dllexport) bool RncSevere(float impulse, float mass, float threshold) { return Severe(impulse, mass, threshold); }
}