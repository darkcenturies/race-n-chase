#pragma once
#include <stdint.h>

// Chapter-owned, zero-initialized POD. No C++ containers cross the compiler
// boundary and no pointers to game resources or names survive the lookup.
struct RncModelSlot {
    uint32_t key;
    int32_t next;
};
struct RncModelIndex {
    int32_t* heads;
    RncModelSlot* slots;
    int32_t capacity;
    int32_t count;
    unsigned probes;
};
using RncReadKey = int (*)(int32_t slot, uint32_t* key);
using RncMatchName = int (*)(int32_t slot, const char* name);
enum { RNC_MODEL_SCAN = -2, RNC_MODEL_MISS = -1 };

extern "C" {
// Search ascending from cursor, then descending below it. A negative direction
// reverses those passes, including the cursor only in the first pass.
int32_t RncModelFind(RncModelIndex* index, int32_t count, RncReadKey read,
                     uint32_t key, const char* name, RncMatchName match,
                     int32_t low, int32_t high, int32_t cursor, int direction);
void RncModelInsert(RncModelIndex* index, int32_t id, uint32_t key);
}

template<int Capacity>
struct RncModelStorage {
    int32_t heads[Capacity];
    RncModelSlot slots[Capacity];
    RncModelIndex index;

    void changed() {
        index.count = 0;
        index.probes = 0;
    }
    RncModelIndex* get() {
        index.heads = heads;
        index.slots = slots;
        index.capacity = Capacity;
        return &index;
    }
};

// Only a bucket selector. Classic chapters confirm candidates with their
// native comparison, even if two distinct names have the same complete key.
inline uint32_t RncModelNameKey(const char* name, unsigned limit) {
    uint32_t value = 2166136261u;
    for (unsigned i = 0; i < limit && name[i]; ++i) {
        unsigned c = static_cast<unsigned char>(name[i]);
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        value = (value ^ c) * 16777619u;
    }
    return value;
}

// Incremental pool reclamation, following ModernCore's ref_pool_fix.cpp.
// Spread the native 64-tick periodic pass across simulation steps. The
// caller owns the phase and always supplies the current pool after reload.
namespace rnc_cpu {
const unsigned referenceSlices = 64;

// Keep addresses stable across allocations and in-memory replay restores.
// One extra native pool is sufficient to absorb a full sweep's worth of
// stale slots. Existing free lists service all releases, including extras.
template<class Ref, unsigned Capacity>
struct ReferenceReserve {
    Ref slots[Capacity];
    unsigned used, phase;

    void reset() { used = phase = 0; }
    Ref* take() { return used < Capacity ? &slots[used++] : 0; }
    unsigned advance() { return phase++ % referenceSlices; }
};

template<class Pool>
inline void pruneSlice(Pool* pool, unsigned phase) {
    if (!pool) return;
    const int size = pool->GetSize();
    if (size <= 0) return;
    const uint64_t slots = static_cast<uint64_t>(size);
    phase %= referenceSlices;
    const int high = size - static_cast<int>(slots * phase / referenceSlices);
    const int low = size - static_cast<int>(slots * (phase + 1) / referenceSlices);
    for (int i = high; i > low; --i) {
        if (auto* entity = pool->GetSlot(i - 1)) entity->PruneReferences();
    }
}
}
