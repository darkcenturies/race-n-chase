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
// Deterministic area samples. The panel state, frame counter and camera
// never participate in picking a location on the engine material.
struct Weights { float a,b,c; };
inline Weights TrianglePoint(int i)
{
    const float r=std::sqrt(std::fmod(.42f+i*.754877666f,1.f));
    const float s=std::fmod(.31f+i*.569840296f,1.f);
    return {1.f-r,r*(1.f-s),r*s};
}
// Position and phase belong to the burning surface. Removing a panel
// cannot change either the heat input or the phase of a rising fold.
struct Tongue { float height,width,heat,phase; };
inline Tongue DancingFlame(float time,int index,float x,float y)
{
    const float phase=time+index*2.399963f;
    const float gust=std::sin(time*.61f+x*5.f+y*3.f);
    const float surge=.5f+.5f*std::sin(phase*.83f+.85f*gust);
    const float lick=surge*surge;
    return {.66f+.93f*lick+.20f*gust+.16f*std::sin(1.43f*phase),
            .22f+.088f*surge+.043f*std::sin(phase*1.17f),
            .48f+.43f*surge+.085f*gust,phase};
}
// A cracked lid relieves pressure at the free edge. Turn the outflow
// continuously away from the closed seams rather than swapping emitters.
inline float Steering(float opening)
{
    const float t=std::clamp(opening*5.f,0.f,1.f);
    return t*t*(3.f-2.f*t);
}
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

// A parcel keeps the properties it had when it left the engine.
// These are visual controls in seconds, metres and relative optical density.
enum class Stage { Steam, HeavySteam, Smoke, Soot, Burning };
struct Plume {
    float life,spread,density,lift,grey;
};
inline Plume Profile(Stage stage)
{
    switch(stage){
        case Stage::Steam:      return {1.38f,.62f,.34f,.73f,.84f};
        case Stage::HeavySteam: return {1.77f,.91f,.52f,.88f,.79f};
        case Stage::Smoke:      return {2.26f,1.21f,.73f,1.04f,.39f};
        case Stage::Soot:       return {2.73f,1.51f,.83f,1.22f,.078f};
        default:                return {3.04f,1.70f,.75f,1.41f,.066f};
    }
}
inline Aerosol EngineCloud(Stage stage,float age,float growth)
{
    const auto p=Profile(stage);
    const float t=std::clamp(age/p.life,0.f,1.f);
    const float fade=(1.f-t)*(1.f-t)*(1.f+2.f*t);
    const auto fuel=stage==Stage::Burning ? Cool(age,false,growth) : Aerosol{};
    return {.115f+p.spread*growth*std::sqrt(t),p.density*fade*std::min(1.f,age*8.f),
            fuel.heat,fuel.tint};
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
