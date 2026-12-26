#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pixel_fire {
enum class Source : unsigned char { Open, Engine, Pool, Jet, Bay };

// Gas entering a narrow seam loses heat to the panel. Keep the combustion
// zone close to that seam and transition continuously to a free plume.
inline float Gap(float setback,float rise)
{
    return (std::max)(0.f,setback)+.8f*(std::max)(0.f,rise);
}
struct Vent {
    float exposure,height,width;
};
inline Vent VentFlow(float opening,float gap)
{
    const float t=std::clamp(opening,0.f,1.f);
    const float leak=std::clamp((gap-.015f)/.46f,0.f,.8f);
    const float exposure=leak+(1.f-leak)*t*t*(3.f-2.f*t);
    return {exposure,.26f+1.51f*exposure,.24f+.26f*exposure};
}

struct Aerosol {
    float radius,density,heat,red,green,blue;
};
inline Aerosol Cool(float age,bool jet,float growth)
{
    const float t=std::clamp(age/(jet?1.82f:2.55f),0.f,1.f);
    const float warm=std::clamp(1.f-(jet?(age-.46f)/1.12f:age/.47f),0.f,1.f);
    const float mix=warm*warm*(3.f-2.f*warm);
    // GTA 2000's STEAM2 gas colour. The engine haze starts amber and
    // both mixtures approach the same cool soot as they entrain air.
    return {.16f+growth*std::sqrt(t), (1.f-t)*(1.f-.42f*t)*std::min(1.f,age*9.f),
            mix*mix, 45.f+165.f*mix, 43.f+(jet?140.f:65.f)*mix, 43.f+mix};
}

struct Light {
    float height, radius, red, green, blue;
};

// Sample game time directly. Faster draws, pauses and additional camera passes
// must not advance flicker or consume any gameplay random numbers.
inline Light Illuminate(float strength, std::uint32_t ms, unsigned seed)
{
    const float size = std::clamp(strength, 0.f, 2.f);
    const float t = float(ms % 60000) * (6.2831853f / 60000.f);
    const float phase = float(seed % 251) * 2.399963f;
    const float pulse = .12f * std::sin(137*t + phase) +
                        .08f * std::sin(311*t - phase) +
                        .05f * std::sin(547*t + phase);
    const float power = size * (1.f + pulse);
    return { .24f + size * (.58f + pulse * .32f), 3.f + 6.f * std::sqrt(size),
             1.7f * power, (.62f + .38f * pulse) * power, .12f * power };
}

// All blasts use the same flash. A fuel spill hands off to its persistent
// ground fire sooner, so both lights only overlap briefly.
inline Light Flash(int ageMs, bool spill)
{
    const float t = std::clamp(ageMs / (spill ? 310.f : 680.f), 0.f, 1.f);
    const float power = ageMs < 0 ? 0.f : (1.f-t)*(1.f-t)*(spill ? 1.2f : 4.f);
    return {1.15f, spill ? 8.f : 15.f, power, power*(.58f-.32f*t), power*.2f*(1.f-t)};
}

struct Flame {
    float width, height, lean, heat;
};

inline Flame Shape(std::uint32_t ms, std::uint32_t expiry, int life, unsigned intensity)
{
    // Native additive flames already shrink and rise. Taper and cool the tip
    // as the particle fades. The expiry distinguishes overlapping emissions.
    const float remaining = float(std::int32_t(expiry - ms));
    const float heat = std::clamp(remaining / float((std::max)(life, 1)), 0.f, 1.f);
    const float phase = float(expiry % 997) * .043f - remaining * .015f;
    return { .32f + .50f * heat, .83f + .24f * std::sin(phase * 1.7f),
             (.34f - .20f * heat) * std::sin(phase),
             (intensity / 255.f) * (std::min)(1.f, heat * 5.f) };
}
}
