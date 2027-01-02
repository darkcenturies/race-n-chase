#pragma once
#include <stdint.h>

namespace rnc { namespace texture {

// All native upload paths can expand to RGBA and use 32-bit byte counts.
// Check dimensions before multiplication, including compressed block tails.
inline bool validImage(uint32_t w, uint32_t h, uint32_t maxSide) {
    return w && h && w <= maxSide && h <= maxSide && w <= UINT32_MAX / 4u / h;
}

inline bool validLevel(uint32_t w, uint32_t h, uint32_t level) {
    return level < 32 && ((w | h) >> level) != 0;
}

inline uint32_t levelBytes(uint32_t w, uint32_t h, uint32_t blockBytes) {
    if (!validImage(w,h,UINT32_MAX)) return 0;
    if (!blockBytes) return w*h*4u;
    if (blockBytes != 8 && blockBytes != 16) return 0;
    const uint64_t bytes = uint64_t((w+3)/4)*((h+3)/4)*blockBytes;
    return bytes <= UINT32_MAX ? uint32_t(bytes) : 0;
}

// Independent Vulkan implementation of the tier policy in ModernCore by
// Softik Inquisitor (https://github.com/xKumorio/ModernCore, b1cdce8).
// The user supplies the maximum. A zero result preserves native sampling.
struct Filter {
    enum Device { Integrated, Small, Entry, Large, Virtual };
    Device device{};
    unsigned maximum{}, tier{}, candidate{}, consecutive{};
    double average{};

    void open(int requested, bool supported, float hardwareLimit, Device type) {
        *this = {};
        if (!supported || !(hardwareLimit >= 2.0f) ||
            (requested!=2 && requested!=4 && requested!=8 && requested!=16)) return;
        device = type;
        maximum = hardwareLimit < float(requested) ? unsigned(hardwareLimit) : unsigned(requested);
        if (type == Virtual) maximum = 2;
        tier = maximum > 4 ? 2 : 1;
    }

    bool needsTiming() const {
        return maximum && device != Virtual && (maximum > 4 || device != Large);
    }

    unsigned value() const {
        if (!maximum) return 0;
        if (tier == 0) return 1;
        return tier == 1 && maximum > 4 ? 4 : maximum;
    }

    unsigned target() const {
        if (device == Large) {
            if (average > 10.) return 1;
            return average < 7. ? 2 : tier;
        }
        if (device == Integrated) {
            if (average > 5.) return 0;
            if ((tier == 2 && average > 3.5) || (tier == 0 && average < 3.5)) return 1;
            return tier == 1 && average < 2. ? 2 : tier;
        }
        const bool entry = device == Entry;
        if (tier == 2 && average > (entry ? 4.5 : 5.)) return 1;
        if (tier == 0 && average < (entry ? 6. : 7.)) return 1;
        if (tier == 1) {
            if (average > (entry ? 8.5 : 10.)) return 0;
            if (average < (entry ? 3. : 3.5)) return 2;
        }
        return tier;
    }

    void sample(double ms) {
        if (!needsTiming() || !(ms > 0. && ms <= 1000.)) return;
        average = average ? average + (ms - average) * .04 : ms;
        unsigned next = target();
        if (next == 2 && maximum <= 4) next = 1;
        if (next == tier || next != candidate) consecutive = 0;
        candidate = next;
        if (next != tier && ++consecutive == 64) {
            tier = next;
            consecutive = 0;
        }
    }
};

inline uint32_t directKey(uint32_t native, bool eligible, unsigned af) {
    return af && eligible ? (native & ~(31u << 12)) | (af << 12) : native;
}

} }
