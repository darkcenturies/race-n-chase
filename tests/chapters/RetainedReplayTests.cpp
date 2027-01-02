#include "RetainedReplay.h"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); std::abort(); } } while (0)

namespace {
struct Run {
    unsigned first, count, pipeline;
    bool operator==(const Run&) const = default;
};
struct Segment {
    std::vector<Run> key;
    bool valid{};
    unsigned handle{};
};
struct Fixture {
    rnc::replay::Cache<Segment,8192> cache;
    unsigned recordings{}, hits{}, draws{};
    bool fail{};
    std::size_t submit(const std::vector<Run>& runs) {
        return cache.submit(runs, 4,
            [](Segment& s) -> auto& { return s.key; },
            [](Run a, Run b) { return a == b; },
            [&](Segment& s, std::size_t first, std::size_t end) {
                CHECK(!s.valid);
                CHECK(s.key.size() == end-first);
                for (std::size_t i = first; i < end; ++i) CHECK(s.key[i-first] == runs[i]);
                if (fail) return false;
                s.handle = ++recordings;
                return true;
            },
            [&](Segment& s, bool hit, unsigned n) {
                CHECK(s.valid && s.handle);
                if (hit) ++hits;
                draws += n;
            });
    }
};
}

int main() {
    Fixture f;
    std::vector<Run> a{{0,2,1},{2,3,2},{5,6,3}};
    CHECK(f.submit(a) == 0);
    f.cache.restart();
    CHECK(f.submit(a) == 3 && f.recordings == 1 && f.draws == 11);
    CHECK(f.submit(a) == 0); // Never reuse a pending buffer.
    f.cache.restart();
    a.back().pipeline = 4;
    CHECK(f.submit(a) == 2 && f.recordings == 2 && f.draws == 16);
    f.cache.restart();
    f.fail = true; // Prefix replayed; tail recording fails.
    CHECK(f.submit(a) == 2 && f.hits == 1 && f.draws == 21);
    f.cache.restart();
    f.fail = false;
    CHECK(f.submit(a) == 3 && f.hits == 2 && f.draws == 32);
    f.cache.restart();
    // An earlier flush moved. The suffix is still at its own argument offset.
    CHECK(f.submit({a.back()}) == 1 && f.hits == 3 && f.draws == 38);
    f.cache.restart();
    a.front().pipeline = 5;
    CHECK(f.submit(a) == 0);
    f.cache.clear();
    CHECK(f.submit(a) == 0);
    CHECK(f.submit({{20,3,1}}) == 0);

    // All entries busy: inline only. No pending slot can be overwritten.
    f.cache.clear();
    for (unsigned i = 0; i < 256; ++i) CHECK(f.submit({{4*i,4,1}}) == 0);
    f.cache.restart();
    for (unsigned i = 0; i < 256; ++i) CHECK(f.submit({{4*i,4,1}}) == 1);
    CHECK(f.submit({{1024,4,1}}) == 0);
    f.cache.restart();
    CHECK(f.submit({{0,4,1}}) == 1);
    CHECK(f.submit({{1024,4,1}}) == 0);
    CHECK(f.submit({{8192,4,1}}) == 0);
    f.cache.restart();
    CHECK(f.submit({{0,4,1}}) == 1);
    CHECK(f.submit({{1024,4,1}}) == 1);

    // Same source pointer, distinct pose. The last row matters too.
    rnc::replay::Palette<16,2> poses;
    unsigned rows[4]{1,2,3,4}, mapped[8]{}, id = ~0u;
    CHECK(poses.append(mapped,rows,id) && id == 0);
    CHECK(poses.append(mapped,rows,id) && id == 0);
    rows[3] = 9;
    CHECK(poses.append(mapped,rows,id) && id == 1);
    CHECK(poses.append(mapped,rows,id) && id == 1);
    rows[3] = 12;
    CHECK(!poses.append(mapped,rows,id));
    CHECK(mapped[3] == 4 && mapped[7] == 9);
    poses.restart();
    CHECK(!poses.append(mapped,nullptr,id));
    CHECK(poses.append(mapped,rows,id) && id == 0 && mapped[3] == 12);
    std::puts("Retained replay and palette checks passed");
}
