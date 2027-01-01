#pragma once

#include <cmath>
#include <cstdint>

namespace SevenRoom {
// Optional Classic map. Positions are relative to the placed building, in metres.
struct Placement {
    int model;
    const char* name;
    float x, y, z, heading, phase;
    bool chat;
};
struct Lens { float x, y, z; bool red; };
struct SweepSettings {
    int periodMs;
    float beats, phaseStep, xBias, xRange, yOffset, yRange, yRate;
    float base, wave, rate, stagger, ripple, rippleRate, accent, speed[4];
};
struct HazeSettings {
    int count;
    float lifetime, phase, turn, bias, reach, decay, density, contrast, delay;
    float x, drift, y, depth, travel, sway, z, rise, lift, width, growth, exponent;
};
struct BeamSettings {
    int samples;
    float target, spread, attenuation, radius, nearClip;
    float opacity, halo, distance, height, range, projection, gain, length, width, depth;
};
struct Color { std::uint8_t r,g,b; };
struct RoomData {
    Placement cast[10]{};
    Lens lenses[4]{};
    int attacks[6]{};
    float bounds[4]{};
    bool valid = false;
    SweepSettings sweep{};
    HazeSettings haze{};
    BeamSettings beam{};
    Color lampColors[2]{}, beamColors[2]{}, hazeColors[2]{};
    bool effects = false;
};
const RoomData& Data();
inline constexpr float tau = 6.28318530718f;
// III's short club loop has two phrases of five unevenly spaced accents.
// Interpolate between attacks in sample frames so that sweeps never jump.
inline constexpr int clubFrames = 31248;
inline float ClubBeat(int frame)
{
    const auto& attacks = Data().attacks;
    constexpr int half = clubFrames / 2;
    const int section = frame / half;
    const int tick = frame % half;
    if (tick < attacks[0])
        return section*5.f + float(tick - attacks[0])/(attacks[5] - attacks[4]);
    int i = 0;
    while (tick >= attacks[i+1]) ++i;
    return section*5.f + i + float(tick - attacks[i])/(attacks[i+1] - attacks[i]);
}

// The front doors and the raised rear landing share the same inner shell.
// Fade through the door reveals, including when leaving via the back steps.
inline float Inside(float x, float y, float z)
{
    const auto& b = Data().bounds;
    const float wall = std::fmin(b[0] - std::abs(x), std::fmin(y - b[1], b[2] - y));
    const float edge = std::fmin(wall, std::fmin(z, b[3] - z));
    const float t = std::fmin(1.f, std::fmax(0.f, .5f + edge*.72f));
    return t*t*(3 - 2*t);
}

struct Aim { float x, y, power; };
inline Aim Sweep(int i, float t, float pulse = 0)
{
    const auto& room = Data();
    if (!room.effects || i<0 || i>=4) return {};
    const auto& s = room.sweep;
    const auto& lens = room.lenses[i];
    const float phase = t * tau / (s.periodMs * .001f);
    const float a = phase * s.speed[i] + i * s.phaseStep;
    return {s.xBias*lens.x + s.xRange*std::sin(a),
            lens.y + s.yOffset + s.yRange*std::cos(s.yRate*a),
            s.base + s.wave*std::sin(s.rate*phase + i*s.stagger) +
            s.ripple*std::sin(s.rippleRate*phase + i) + s.accent*pulse};
}

// Fixed phase offsets avoid any backlog after pausing or walking back in,
// and never advance the simulation RNG.
struct Puff { float x, y, z, width, opacity; };
inline Puff Cloud(int side, int j, float t)
{
    const auto& room = Data();
    if (!room.effects) return {};
    const auto& h = room.haze;
    const float age = std::fmod(t/h.lifetime + float(j)/h.count + side*h.phase, 1.f);
    const float w = j*h.turn + side;
    const float d = h.bias + h.reach*(1 - std::exp(-h.decay*age));
    const float intensity = h.density + h.contrast*std::cos((t/h.lifetime - age + side*h.delay)*tau);
    return {(side ? 1.f : -1.f)*(h.x - h.drift*d),
            h.y - h.depth*d - age*(h.travel + h.sway*std::sin(w)),
            h.z + age*(h.rise + h.lift*std::cos(w)),
            h.width + h.growth*age,
            intensity*std::pow(std::fmax(0.f,std::sin(age*tau*.5f)), h.exponent)};
}

void OnEvent(std::uint32_t event);
void DrawHaze();
}
