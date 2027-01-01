#pragma once
#include "Catalog.h"
#include <array>
#include <string_view>

namespace rnc::chapters {
struct Placement {
    uint32_t model;
    std::array<float, 3> position;
    std::array<float, 4> rotation{};
    std::array<float, 3> scale{1,1,1};
    // Packed sector samples currently supply only a translation.
    bool hasRotation = false;
};

Placement parsePlacement(const Mount&, std::string_view line);

// Original text IPL instances in DAT order, in native world coordinates.
// Binary streams and non-instance sections do not contribute placements.
// Unsupported or malformed input raises an error instead of returning a partial map.
std::vector<Placement> readPlacements(const Mount&, const std::filesystem::path& manifest);
}
