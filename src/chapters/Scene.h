#pragma once
#include "content/Placements.h"
#include <cstdint>
#include <span>
#include <string>

namespace rnc::chapters {
struct Campaign;

// Positions only. Sector references can repeat across render passes.
// Namespaces for model numbers, LODs and interiors remain chapter-local.
struct Scene {
    std::vector<Placement> objects;
    std::size_t sectors = 0;
    static Scene read(const Campaign& campaign);
    void appendBinary(std::span<const std::uint8_t> bytes);
    std::string density() const;
};
}
