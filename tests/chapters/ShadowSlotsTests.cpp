#include "ShadowSlots.h"
#include <cstdlib>

struct Item { uint64_t id; const void* geometry; };
static void check(bool result) { if (!result) std::abort(); }

int main() {
    rnc_shadow::Slots cache{};
    Item pool[32]{};
    auto lookup=[&](uint64_t id) {
        return cache.find(pool,32,id,&Item::id,&Item::geometry);
    };
    check(lookup(0)==32);
    pool[4]={0,pool};
    check(lookup(0)==4);
    pool[4].geometry=nullptr;
    check(lookup(0)==32);
    pool[22]={0,pool};
    check(lookup(0)==22);
    pool[22]={1,pool};
    check(lookup(0)==32 && lookup(1)==22);
    // Two 64-bit keys with identical low halves remain distinct.
    pool[12]={uint64_t(1)<<32|1,pool};
    for (unsigned i=0;i<1000;++i) {
        check(lookup(1)==22);
        check(lookup(pool[12].id)==12);
        // Same hash, different value. Neither entry can mask a live owner.
        pool[5]={uint64_t(1)<<32,pool};
        check(lookup(pool[5].id)==5);
        check(lookup(1)==22);
    }
}
