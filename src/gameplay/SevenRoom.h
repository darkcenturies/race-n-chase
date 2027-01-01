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
struct RoomData {
    Placement cast[10]{};
    Lens lenses[4]{};
    int attacks[6]{};
    float bounds[4]{};
    bool valid = false;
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
    const auto& lenses = Data().lenses;
    const float phase = t * tau / 12;
    const float a = phase * (i < 2 ? 2 : 1) + i * 1.57f;
    return {-.19f*lenses[i].x + 1.03f*std::sin(a),
            lenses[i].y - 1.42f + .85f*std::cos(2*a),
            .86f + .28f*std::sin(4*phase + i*1.95f) + .09f*std::sin(12*phase + i) + .075f*pulse};
}

// Two independent six-second trails. Fixed phase offsets avoid any backlog
// after pausing or walking back in, and never advance the simulation RNG.
struct Puff { float x, y, z, width, opacity; };
inline Puff Cloud(int side, int j, float t)
{
    const float age = std::fmod(t/6 + j/20.f + side*.32f, 1.f);
    const float w = j*2.39f + side;
    const float d = .05f + 2.62f*(1 - std::exp(-2*age));
    const float intensity = .37f + .23f*std::cos((t/6 - age + side*.23f)*tau);
    return {(side ? 1.f : -1.f)*(2.70f - .96f*d),
            10 - .28f*d - age*(2.25f + .52f*std::sin(w)),
            .2513223f + age*(1.09f + .28f*std::cos(w)),
            .36f + 2.15f*age,
            intensity*std::pow(std::sin(age*tau*.5f), .65f)};
}

void OnEvent(std::uint32_t event);
void DrawHaze();
}
