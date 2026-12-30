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
inline constexpr Placement cast[] = {
    {39, "prostitute",  -.56f, 6.42f, .55f, -154, .32f, false},
    {40, "prostitute2", 2.88f, 8.62f, .55f,  143, .83f, false},
    {54, "docker2",    -3.23f,-3.96f,    0,  -94, .02f, false},
    {61, "b_man3",     -1.48f, 5.51f,    0,  -38, .57f, false},
    {36, "female03",   -2.18f, 4.00f,    0,  -53, .08f, false},
    {49, "li_man1",    -1.03f, 4.62f,    0,  124, .24f, true},
    {66, "mod_wom",     1.87f, 5.48f,    0,   33, .62f, false},
    {81, "cas_man",    -1.46f,-4.08f,    0,   86, .15f, false},
    {62, "b_wom1",       .02f,-3.56f,    0,  -95, .51f, false},
    {59, "b_man1",      1.25f,-3.68f,    0,   85, .75f, true},
};

struct Lens { float x, y, z; bool red; };
inline constexpr Lens lenses[] = {
    {-1.60f, 7.77f, 3.32f, true},  {1.60f, 7.77f, 3.32f, false},
    {-1.84f, 9.78f, 3.32f, false}, {1.84f, 9.78f, 3.32f, true},
};
inline constexpr float tau = 6.28318530718f;
// III's short club loop has two phrases of five unevenly spaced accents.
// Interpolate between attacks in sample frames so that sweeps never jump.
inline constexpr int clubFrames = 31248;
inline float ClubBeat(int frame)
{
    constexpr int attacks[] = {240, 3120, 7020, 9960, 12840, 15864};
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
    const float wall = std::fmin(4.f - std::abs(x), std::fmin(y + 6.f, 11.75f - y));
    const float edge = std::fmin(wall, std::fmin(z, 3.97f - z));
    const float t = std::fmin(1.f, std::fmax(0.f, .5f + edge*.72f));
    return t*t*(3 - 2*t);
}

struct Aim { float x, y, power; };
inline Aim Sweep(int i, float t, float pulse = 0)
{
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
