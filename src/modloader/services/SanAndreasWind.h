#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Adapted from gta-reversed, CWeather::Update (SA 1.0 US, 0x72C398..0x72C63C).
// https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Weather.cpp
// Keep III's own interpolated weather strength and weather transitions. The
// metres/second conversion is an artistic scale for the Liberty City scene.
namespace sa_wind {
struct Velocity { float x,y,z; };
inline Velocity Sample(float wind, std::uint32_t ms)
{
    constexpr float direction[] = {.5f,-.3f,.8f,0,-.4f,-.8f,.3f,-.1f,-.9f,-.5f,.7f,.7f,.3f,.7f,0,-.5f};
    constexpr float amplitude[] = {1,.5f,1,.2f,.4f,1,1,1,1,.8f,0,1,1,.7f,1,1};
    const auto sample = [ms](const float* values, unsigned period, unsigned offset) {
        const unsigned i = (ms / period + offset) & 15u;
        float t = float(ms % period) / float(period);
        if (period != 256) t = .5f - .5f * std::cos(t * 3.14159265f);
        return values[i] + (values[(i+1)&15u] - values[i]) * t;
    };
    const float strength = std::clamp(wind, 0.f, 1.f);
    const float gust = (std::max)(0.f, strength - .5f) * .4f;
    const float scale = 5.f * sample(amplitude, 2048, 0);
    const auto axis = [&](unsigned phase) {
        const float base = phase == 6 ? 0.f : .7f;
        const float change = phase == 6 ? .2f : .4f;
        return scale * (strength * (base + change * sample(direction,1024,phase)) +
                        gust * sample(direction,256,phase));
    };
    return {axis(0),axis(3),axis(6)};
}
}
