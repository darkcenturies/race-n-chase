#pragma once
#include <string>
#include <unordered_map>

namespace rnc::chapters {
struct Campaign;

struct Model {
    std::string name, txd; // Archive stems, without DFF and TXD extensions.
    float distance{};      // Furthest intact LOD in world units.
    unsigned flags{}, timeOn{}, timeOff{24};

    bool active(unsigned hour) const noexcept {
        return timeOn > timeOff ? hour >= timeOn || hour < timeOff
                                : hour >= timeOn && hour < timeOff;
    }
};

using Models = std::unordered_map<unsigned, Model>;
Models readModels(const Campaign&);
} // namespace rnc::chapters
