#pragma once
#include <cstdint>
#include "NavigationColour.hpp"
#include "UiPalette.h"

namespace gta2k {
constexpr std::int8_t DefaultObjectiveColour=5;
constexpr std::int8_t DefaultMissionGpsColour=3,DefaultCueColour=6;
constexpr std::int8_t DefaultWaypointColour=6,DefaultWaypointGpsColour=6;
constexpr std::int8_t DefaultArrowColour=3,DefaultMoneyClockColour=3;
constexpr std::int8_t DefaultWorldArrowColour=6;
inline bool RedObjectiveColour(std::uint32_t colour){
    const unsigned r=colour>>24,g=(colour>>16)&255,b=(colour>>8)&255;
    return r>0 && r>g*2 && r>b*3/2;
}
inline std::uint32_t ObjectiveColour(int choice,std::uint32_t original){
    constexpr std::uint32_t colours[]={0,DarkRedRGBA,extended::DefaultNavigationColour,UiYellowRGBA,0xFFFFFFFF,ObjectiveGreenRGBA,CueRedRGBA};
    return choice>0 && choice<7 ? (colours[choice]&0xFFFFFF00u)|(original&255u) : original;
}
// Turn the waypoint's coloured fill into a tintable mask, retaining black
// outlines, antialiasing and alpha. The installed texture is never modified.
inline void ObjectiveMaskPixel(std::uint8_t* pixel){
    const auto value= pixel[0]>pixel[1] ? pixel[0] : pixel[1];
    const auto intensity=value>pixel[2] ? value : pixel[2];
    pixel[0]=pixel[1]=pixel[2]=intensity;
}
}
