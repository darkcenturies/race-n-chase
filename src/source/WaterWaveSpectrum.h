#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace gta2k::water {
using Vector = std::array<float, 4>;
constexpr float Tau = 6.28318530718f;

inline float UnitNoise(unsigned key)
{
    key ^= key >> 16;
    key *= 0x7feb352du;
    key ^= key >> 15;
    key *= 0x846ca68bu;
    return float((key ^ (key >> 16)) & 65535u) / 65535.f;
}

struct SpectrumInput {
    float time, storm, radius;
    float swellHeight, swellFrequency, crestCompression;
};

struct Spectrum {
    std::array<Vector, 4> axes;
    std::array<Vector, 2> strengths;
    Vector crestWeights;
    std::array<Vector, 11> ocean;
};

inline Spectrum BuildSpectrum(const SpectrumInput& input)
{
    struct Swell { float heading, waveNumber, calmHeight, stormHeight, groupTime; };
    constexpr std::array<Swell, 4> swells{{
        {.58f, .143f, .83f, 1.99f, 23.f},
        {.41f, .207f, .63f, 1.48f, 17.f},
        {2.05f, .389f, .26f, .59f, 13.f},
        {-.51f, .632f, .15f, .31f, 9.f}
    }};

    Spectrum result{};
    auto& [heights, compression] = result.strengths;
    float totalHeight = 0.f, totalCompression = 0.f;
    for (unsigned i = 0; i < swells.size(); ++i) {
        const auto& wave = swells[i];
        const unsigned seed = 18571u + 977u * i;
        const float group = input.time / wave.groupTime;
        const auto cell = unsigned(std::floor(group));
        const float frac = group - float(cell);
        const float blend = frac * frac * (3.f - 2.f * frac);
        const float gust = UnitNoise(seed + cell) * (1.f - blend) + UnitNoise(seed + cell + 1u) * blend;
        const float k = wave.waveNumber * input.swellFrequency;
        const double phase = double(Tau) * UnitNoise(seed) - double(input.time) * std::sqrt(9.81 * k);
        result.axes[i] = {std::cos(wave.heading), std::sin(wave.heading), k, float(std::remainder(phase, double(Tau)))};
        heights[i] = (wave.calmHeight + (wave.stormHeight - wave.calmHeight) * input.storm) *
                     input.swellHeight * (.79f + .42f * gust);
        compression[i] = heights[i] * k * (.94f + .44f * input.storm);
        totalHeight += heights[i];
        totalCompression += compression[i];
    }

    const float compressionLimit = (std::min)(1.f, input.crestCompression / totalCompression);
    for (unsigned i = 0; i < swells.size(); ++i) {
        compression[i] *= compressionLimit;
        result.crestWeights[i] = heights[i] / totalHeight;
    }

    // The shader drops short waves before their footprints alias.
    constexpr float headings[]{.74f, .26f, .28f, .64f, .43f, .76f};
    constexpr float waveNumbers[]{.31f, .57f, .86f, 1.19f, 1.73f, 2.51f};
    constexpr float slopes[]{.038f, .032f, .057f, .078f, .071f, .053f};
    const auto& axes = result.axes;
    auto& ocean = result.ocean;
    for (unsigned i = 0; i < 4; ++i) ocean[i] = {axes[0][i], axes[1][i], 0.f, 0.f};
    ocean[4] = {heights[0] * axes[0][2] * .36f, heights[1] * axes[1][2] * .36f, 0.f, 0.f};
    for (unsigned i = 0; i < 6; ++i) {
        const float k = waveNumbers[i] * input.swellFrequency;
        const double phase = double(Tau) * UnitNoise(51727u + 791u * i) - double(input.time) * std::sqrt(9.81 * k);
        const unsigned band = (i + 2) / 4 * 5, column = (i + 2) % 4;
        ocean[band][column] = std::cos(headings[i]);
        ocean[band + 1][column] = std::sin(headings[i]);
        ocean[band + 2][column] = k;
        ocean[band + 3][column] = float(std::remainder(phase, double(Tau)));
        ocean[band + 4][column] = slopes[i] * (1.f + .46f * input.storm);
    }
    ocean[10] = {input.radius * .69f, input.radius * 1.38f, 0.f, 0.f};
    return result;
}

// Evaluate the vertex shader's four geometric swells in world space. The
// camera's mesh LOD and normal-map detail must not change a body's buoyancy.
inline float SurfaceRise(const Spectrum& waves, float x, float y, float shallow)
{
    const float t = std::clamp(((1.f-shallow)*8.f-.4f)/5.6f,0.f,1.f);
    const float weight = .14f+.86f*t*t*(3.f-2.f*t);
    float u=x, v=y;
    for(unsigned step=0;;++step) {
        float sx=0.f, sy=0.f, rise=0.f, xx=1.f, yy=1.f, xy=0.f;
        for(unsigned i=0;i<4;++i) {
            const auto& axis=waves.axes[i];
            const float phase=(u*axis[0]+v*axis[1])*axis[2]+axis[3];
            const float top=std::sin(phase);
            const float compression=weight*waves.strengths[1][i];
            const float slide=compression*std::cos(phase)/axis[2];
            sx+=slide*axis[0];
            sy+=slide*axis[1];
            rise+=top*waves.strengths[0][i];
            xx-=compression*top*axis[0]*axis[0];
            yy-=compression*top*axis[1]*axis[1];
            xy-=compression*top*axis[0]*axis[1];
        }
        // Invert the horizontal crest compression at the body's XY. The
        // spectrum caps total compression below one, so the map cannot fold.
        const float dx=(u-x)+sx, dy=(v-y)+sy;
        if(step==4 || dx*dx+dy*dy<1.e-6f) return rise*weight;
        const float det=xx*yy-xy*xy;
        u-=(yy*dx-xy*dy)/det;
        v-=(xx*dy-xy*dx)/det;
    }
}
}
