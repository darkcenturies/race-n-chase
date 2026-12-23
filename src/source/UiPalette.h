#pragma once
#include <cstdint>

namespace gta2k {
// Shared role swatches. Opacity and 3D shading are independent of hue.
inline constexpr std::uint32_t UiYellowRGBA=0xFFFF00FFu;
inline constexpr std::uint32_t CueRedRGBA=0xFF0000FFu;
inline constexpr std::uint32_t DarkRedRGBA=0xAD272DFFu;
inline constexpr std::uint8_t UiYellowR=UiYellowRGBA>>24;
inline constexpr std::uint8_t UiYellowG=(UiYellowRGBA>>16)&255;
inline constexpr std::uint8_t UiYellowB=(UiYellowRGBA>>8)&255;
// Money-message green in the pinned pickup implementation.
inline constexpr std::uint32_t ObjectiveGreenRGBA=0x00FF00FFu;
inline constexpr std::uint32_t NativeTextGreenRGBA=0x5FA06AFFu;
template<class Colour> inline Colour UiYellow(std::uint8_t alpha=255){
    return {UiYellowR,UiYellowG,UiYellowB,alpha};
}
template<class Colour> inline constexpr Colour Swatch(std::uint32_t rgba,std::uint8_t alpha=255){
    return {std::uint8_t(rgba>>24),std::uint8_t((rgba>>16)&255),std::uint8_t((rgba>>8)&255),alpha};
}
inline constexpr std::int8_t DefaultMenuTheme=3; // Yellow, Green, Blue, Red.
}
