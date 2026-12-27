#pragma once
#include <cstdint>
namespace gta2k {
// Stable sections of the 60 FPS reference show roughly 0.6 s on / 0.6 s off.
inline bool ObjectiveBlipOn(std::uint32_t uiMilliseconds){return uiMilliseconds%1200u<600u;}
}
