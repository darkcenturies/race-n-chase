#pragma once
#include <initializer_list>

// Apply only to the Open Beta Story map. The original data and save format
// stay intact, including the individual stunt flags and package counters.
namespace BetaLocations {
inline bool Bedford()
{
    return CollectionFeatures::Component("beta-bedford-avenue-trees", false) ||
           CollectionFeatures::Component("beta-fulger-portland", false) ||
           CollectionFeatures::Component("loose-vehicle-0eff1d785ce98a777220", false); // Bedford Point Roads
}

inline bool Newport()
{
    return CollectionFeatures::Component("beta-fulger-portland", false) ||
           CollectionFeatures::Component("loose-vehicle-27ac9270bc9961b51631", false); // Staunton Waterfront
}

inline bool Campus()
{
    return CollectionFeatures::Component("beta-campus-ground", false) ||
           CollectionFeatures::Component("loose-vehicle-d80887a9137c045fb80b", false); // Beta Liberty Campus
}

// Saved pickups already exist when the map changes. Match only the exact
// original or relocated position and move the same object between sectors.
template<class Point>
bool Move(Point& p)
{
    if (!CollectionFeatures::BetaStory()) return false;
    struct Site { float x, y, z; };
    struct Pair { Site retail, beta; bool (*active)(); };
    static const Pair sites[] = {
        {{174.0625f,-1259.5f,32.0625f}, {87,-1434,31.5f}, Bedford}, // courthouse portico
        {{145,-1584,30.6875f}, {149.125f,-1534.3125f,30.6875f}, Bedford}, // moved footbridge
        {{223.0625f,-272.1875f,16.0625f}, {223,-268,17}, Campus}, // lawn by the campus wall
    };
    for (const auto& site : sites) {
        auto at = [&](Site a){ return p.x == a.x && p.y == a.y && p.z == a.z; };
        if (!at(site.retail) && !at(site.beta)) continue;
        const Site dest = site.active() ? site.beta : site.retail;
        if (at(dest)) return false;
        p.x = dest.x; p.y = dest.y; p.z = dest.z;
        return true;
    }
    return false;
}

// Only the PC unique jump thread is relevant. Other Story edits can differ.
// SCM floats are signed sixteenths. Preserve opcode widths, the original
// PARK / COM_EAS gates, airborne checks, awards and return addresses.
inline void Jumps(unsigned char* code, unsigned size)
{
    if (size < 80477 || !CollectionFeatures::BetaStory()) return;
    unsigned hash = 2166136261u;
    for (unsigned i = 75220; i < 80477; ++i)
        hash = (hash ^ code[i]) * 16777619u;
    if (hash != 0x8baaa122u) return;
    auto write = [&](unsigned offset, unsigned stride, std::initializer_list<float> values) {
        for (float value : values) {
            unsigned bits = static_cast<unsigned>(static_cast<int>(value * 16));
            code[offset] = static_cast<unsigned char>(bits);
            code[offset+1] = static_cast<unsigned char>(bits >> 8);
            offset += stride;
        }
    };
    if (Bedford()) {
        // #12 westbound over the park fence. Clear the first carriageway.
        write(76528+6, 3, {11,-704,29.5f, 3,3,2});
        write(76567+6, 8, {-1,-716,29});
        write(78453+6, 3, {-15,-704,31, 1,6,7});
    }
    if (Newport()) {
        // #14 northbound off the sloped lip beside the plaza steps.
        write(76436+6, 3, {310,-856, 3,4});
        write(76469+6, 8, {323,-844,29});
        write(78583+6, 3, {310,-832, 6,3});
    }
}
}
