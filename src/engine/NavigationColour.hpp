#pragma once
#include <algorithm>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>

namespace extended {
// Dark face of the blue mission arrow, packed as RGBA.
constexpr std::uint32_t DefaultNavigationColour = 0x00398CFFu;
inline std::uint32_t ParseNavigationColour(const std::string& text) {
    std::istringstream input(text);
    int red, green, blue;
    char comma1, comma2;
    if (!(input >> red >> comma1 >> green >> comma2 >> blue) ||
        comma1 != ',' || comma2 != ',' || red < 0 || red > 255 ||
        green < 0 || green > 255 || blue < 0 || blue > 255)
        throw std::runtime_error("GPS.ColorRGB requires three integers from 0 to 255");
    input >> std::ws;
    if (!input.eof()) throw std::runtime_error("Unexpected data after GPS.ColorRGB");
    return (std::uint32_t(red) << 24) | (std::uint32_t(green) << 16) |
           (std::uint32_t(blue) << 8) | 255u;
}
inline void NeutralWaypointPixel(std::uint8_t* rgba) noexcept {
    // Preserve coverage, dark outlines and shading while removing baked-in hue.
    const auto brightness = (std::max)({rgba[0], rgba[1], rgba[2]});
    rgba[0] = rgba[1] = rgba[2] = brightness;
}
}
