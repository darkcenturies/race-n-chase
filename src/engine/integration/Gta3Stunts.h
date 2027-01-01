#pragma once
#include "MapLocations.h"

// Only the known GTA III PC unique-stunt thread. Offsets, strides and field
// widths belong to this SCM layout and are never supplied by a map file.
// No change to jump IDs, zone gates, award logic, flags or return addresses.
namespace Gta3Stunts {
inline void Apply(unsigned char* code, unsigned size)
{
    if (!code || size < 80477) return;
    const auto& jumps = MapLocations::current().jumps;
    if (jumps.empty()) return;
    // Check the whole set before writing. SCM stores signed sixteenths.
    auto fits = [](const float* values, unsigned count) {
        for (unsigned i = 0; i < count; ++i) {
            float v = values[i];
            if (v < -2048 || v >= 2048 || std::trunc(v*16) != v*16) return false;
        }
        return true;
    };
    for (const auto& jump : jumps) {
        if (!(jump.id == 12 && jump.dimensions == 3) && !(jump.id == 14 && jump.dimensions == 2)) return;
        if (!fits(jump.start,2*jump.dimensions) || !fits(jump.checkpoint,2*jump.dimensions) ||
            !fits(jump.camera,3)) return;
    }
    unsigned hash = 2166136261u;
    for (unsigned i = 75220; i < 80477; ++i)
        hash = (hash ^ code[i]) * 16777619u;
    if (hash != 0x8baaa122u) return;

    auto write = [&](unsigned op, unsigned stride, const float* values, unsigned count) {
        for (unsigned i = 0; i < count; ++i) {
            const unsigned at = op + 6 + stride*i;
            const auto bits = static_cast<unsigned>(static_cast<int>(values[i] * 16));
            code[at] = static_cast<unsigned char>(bits);
            code[at+1] = static_cast<unsigned char>(bits >> 8);
        }
    };
    for (const auto& jump : jumps) {
        if (!jump.active()) continue;
        if (jump.id == 12 && jump.dimensions == 3) {
            write(76528,3,jump.start,6);
            write(76567,8,jump.camera,3);
            write(78453,3,jump.checkpoint,6);
        } else if (jump.id == 14 && jump.dimensions == 2) {
            write(76436,3,jump.start,4);
            write(76469,8,jump.camera,3);
            write(78583,3,jump.checkpoint,4);
        }
    }
}
}
