#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pixel_fire {
enum class Source : unsigned char { Open, Engine, Pool, Jet, Bay };

inline float Exposure(float opening,float clearance)
{
    const float t=std::clamp(opening,0.f,1.f);
    const float gap=std::clamp((clearance-.08f)/.65f,0.f,.65f);
    return gap+(1.f-gap)*t*t*(3.f-2.f*t);
}

// Follow the connected underside away from the ignition point. Stop at
// the first clear column, even if a second folded section lies beyond it.
constexpr int Directions=40;
struct Route {
    static constexpr int Steps=24;
    float ceiling[Steps+1]{};
    int covered=0;
    float step=0;
};
template<class Sample>
inline Route Trace(float span,Sample sample)
{
    Route path;
    path.step=span/Route::Steps;
    for(int i=0;i<=Route::Steps;++i){
        if(!sample(i*path.step,path.ceiling[i]))break;
        ++path.covered;
    }
    return path;
}

struct Aerosol {
    float radius,density,heat,tint;
};
inline Aerosol Cool(float age,bool jet,float growth)
{
    const float t=std::clamp(age/(jet?1.82f:2.55f),0.f,1.f);
    const float warm=std::clamp(1.f-(jet?(age-.46f)/1.12f:age/.47f),0.f,1.f);
    const float mix=warm*warm*(3.f-2.f*warm);
    // Keep the underlying vapour cool. The multicolour detail comes
    // from the Alpha Edition pointlight, independently of flame heat.
    return {.16f+growth*std::sqrt(t), (1.f-t)*(1.f-.42f*t)*std::min(1.f,age*9.f),
            mix*mix, std::clamp(1.24f-age*(jet?.86f:1.04f),0.f,1.f)*(jet?.68f:.18f)};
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
