#pragma once
#include <stdint.h>

// Each active static shadow has a unique owner ID. Keep only a slot hint,
// never a polygon pointer. Empty/recycled slots and hash collisions fall
// through to the original lookup, including after loading or changing areas.
namespace rnc_shadow {
struct Slots {
    unsigned hints[256];
    template<class Item, class Key, class Id, class Polys>
    unsigned find(Item* pool, unsigned capacity, Key key, Id Item::*id, Polys Item::*polys) {
        const uint64_t value=static_cast<uint64_t>(key);
        uint32_t mix=uint32_t(value)^uint32_t(value>>32);
        mix^=mix>>16;
        unsigned& slot=hints[(mix*2654435761u)>>24];
        if (slot<capacity && pool[slot].*polys && pool[slot].*id==key) return slot;
        for (unsigned i=0;i<capacity;++i) {
            if (pool[i].*id==key && pool[i].*polys) {
                slot=i;
                return i;
            }
        }
        // Never memoize a miss. Streaming can introduce a receiver before
        // the next call, and a missing polygon can also mean pool pressure.
        return capacity;
    }
};
}
