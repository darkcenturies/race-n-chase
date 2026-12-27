#pragma once
#include <algorithm>
#include <cstdint>
namespace gta2k {
// The on-foot location banner owns the common translucent HUD panel palette.
template<class Colour> constexpr Colour LocationPanel(std::uint8_t fade){
    return Colour{80,64,128,std::uint8_t(fade/2)};
}
template<class Colour> Colour HelpPanel(float nativeFade){
    // Help peaks at 225 rather than the banner's 255. Normalize its existing
    // fade so both panels have exactly the same steady opacity (127/255).
    const auto fade=std::uint8_t(std::clamp(nativeFade,0.f,225.f)*255.f/225.f);
    return LocationPanel<Colour>(fade);
}
}
