#include "ModernCpu.h"
#include "CoreTrace.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

// Indexed resource lookup informed by ModernCore (Softik Inquisitor, 2026,
// CC BY-NC-SA 4.0), src/sim/cpu_opt_gta.cpp, and the reSA modern.h port.
// https://github.com/xKumorio/ModernCore/tree/16f810b83e203f3a2bbe924ad970578c505693e6
// This implementation operates on native slot readers, including text names,
// range limits, both cursor directions and incremental dictionary insertion.
namespace {
int32_t& head(RncModelIndex& index, uint32_t key) {
    return index.heads[key % static_cast<uint32_t>(index.capacity)];
}

bool verify() {
#ifdef _MSC_VER
    static const bool enabled = [] {
        size_t length = 0;
        return getenv_s(&length, nullptr, 0, "RESA_MC_VERIFY") == 0 && length != 0;
    }();
#else
    static const bool enabled = std::getenv("RESA_MC_VERIFY") != nullptr;
#endif
    return enabled;
}
}

extern "C" void RncModelInsert(RncModelIndex* index, int32_t id, uint32_t key) {
    // Called only for a newly allocated slot. Deletion invalidates the index.
    if (id < 0 || id >= index->count) return;
    auto* link = &head(*index, key);
    while (*link >= 0 && *link < id) link = &index->slots[*link].next;
    if (*link == id) return;
    index->slots[id] = {key, *link};
    *link = id;
}

extern "C" int32_t RncModelFind(RncModelIndex* index, int32_t count, RncReadKey read,
                                uint32_t key, const char* name, RncMatchName match,
                                int32_t low, int32_t high, int32_t cursor, int direction) {
    if (low > high || count <= 0) return RNC_MODEL_MISS;
    if (low < 0 || high >= count || count > index->capacity) return RNC_MODEL_SCAN;
    if (index->count != count) {
        // During bulk loads native scans avoid rebuilding after every edit.
        if (++index->probes < 16) return RNC_MODEL_SCAN;
        RncCoreHit(31);
        std::fill_n(index->heads, index->capacity, -1);
        for (int32_t i = count - 1; i >= 0; --i) {
            uint32_t value;
            if (!read(i, &value)) continue;
            auto& first = head(*index, value);
            index->slots[i] = {value, first};
            first = i;
        }
        index->count = count;
    }

    RncCoreHit(30);
    int32_t result = RNC_MODEL_MISS;
    for (int32_t i = head(*index, key); i >= 0 && i <= high; i = index->slots[i].next) {
        if (i < low || index->slots[i].key != key || (match && !match(i, name))) continue;
        if (direction < 0 && i > cursor && result >= 0) break;
        result = i;
        if (i >= cursor) break;
    }
    if (verify()) {
        int32_t expected = RNC_MODEL_MISS;
        auto matches = [&](int32_t i) {
            uint32_t value;
            return read(i, &value) && value == key && (!match || match(i, name));
        };
        const int32_t start = std::clamp(cursor, low, high);
        const int step = direction < 0 ? -1 : 1;
        for (int32_t i = start; i >= low && i <= high; i += step)
            if (matches(i)) { expected = i; break; }
        if (expected < 0)
            for (int32_t i = start - step; i >= low && i <= high; i -= step)
                if (matches(i)) { expected = i; break; }
        if (result != expected) {
            std::fprintf(stderr, "Model lookup mismatch for %u: %d vs %d\n", key, result, expected);
            std::abort();
        }
    }
    return result;
}
