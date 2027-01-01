#include "StreamingCore.h"
#include <array>
#include <algorithm>
#include <limits>
#include <cstdio>
#include <cstdlib>
#include <random>

namespace {
void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "Streaming test failed: %s\n", message);
        std::exit(1);
    }
}

void sectors() {
    const RncStreamArea area{1.f, -2.f, -4.f, -7.f, 6.f, 3.f, 25.f};
    float distance = 0.f;
    require(!area.measure(1.f, 3.f, distance) && !area.measure(-4.f, -2.f, distance), "open edges");
    require(!area.measure(4.f, 2.f, distance), "strict radius");
    require(!area.measure(std::numeric_limits<float>::quiet_NaN(), 0.f, distance), "unordered coordinate");
    require(area.measure(2.f, 1.f, distance) && distance == 10.f, "squared distance");
    std::mt19937 rng{0x2a415u};
    std::uniform_real_distribution<float> range(-9.f, 9.f);
    for (unsigned trial = 0; trial < 25000; ++trial) {
        const float x = range(rng), y = range(rng), lod = range(rng);
        const float limit = std::min(lod * lod, area.radiusSquared);
        const bool expected = area.lowX < x && x < area.highX && area.lowY < y && y < area.highY &&
            (area.x - x) * (area.x - x) + (area.y - y) * (area.y - y) < limit;
        const bool actual = area.measure(x, y, distance) && distance < limit;
        require(actual == expected, "sector prefilter changed LOD selection");
    }
}

struct Queue {
    struct Request {
        uint32_t sector;
        bool priority, blocked;
    };
    Request requests[32]{};
    int32_t count{}, priority{}, cursor{}, scans{};
    bool replenish{};

    static int32_t visit(void* state, int restart, int filter, uint32_t* sector) {
        auto& q = *static_cast<Queue*>(state);
        if (restart) {
            q.cursor = 0;
            ++q.scans;
        }
        if (q.cursor == q.count) return -1;
        const auto id = q.cursor++;
        const auto& r = q.requests[id];
        if (q.replenish) ++q.priority;
        if ((filter && !r.priority) || r.blocked) return -2;
        *sector = r.sector;
        return id;
    }

    int choose(uint32_t from, bool filter = true) {
        return RncStreamChoose(from, filter, &priority, this, visit);
    }

    // An independent reference: rank sectors before the cursor after all
    // sectors at or beyond it, keeping the lowest queue index on ties.
    int expected(uint32_t from, bool filter) const {
        uint64_t best = UINT64_MAX;
        int result = -1;
        for (int i = 0; i < count; ++i) {
            auto r = requests[i];
            if (r.blocked || (filter && !r.priority) || r.sector == UINT32_MAX) continue;
            uint64_t key = r.sector;
            if (r.sector < from) key += 1ull << 32;
            if (key < best) {
                best = key;
                result = i;
            }
        }
        return result;
    }
};

void selection() {
    Queue q{{{10,true,true},{9,false,false},{15,false,false},{9,false,false}},4,1};
    require(q.choose(30) == 1 && q.priority == 0 && q.scans == 2, "fallback, wrap, stable ties");
    require(q.choose(15) == 2 && q.cursor == q.count, "exact match still completes scan");
    q.replenish = true;
    q.count = 1;
    q.scans = 0;
    require(q.choose(0) == -1 && q.scans == 2 && q.priority > 0, "bounded retry on blocked requests");

    std::mt19937 rng{0x4ca51u};
    for (unsigned trial = 0; trial < 25000; ++trial) {
        Queue random;
        random.count = int(rng() % 33);
        for (int i = 0; i < random.count; ++i) {
            auto& r = random.requests[i];
            r.sector = trial & 1 ? uint32_t(rng()) : uint32_t(rng() % 8);
            r.priority = rng() % 4 == 0;
            r.blocked = rng() % 3 == 0;
            random.priority += r.priority;
        }
        const uint32_t cursor = trial & 1 ? uint32_t(rng()) : uint32_t(rng() % 8);
        const bool filter = rng() % 2 == 0;
        int expected = random.expected(cursor, filter && random.priority);
        if (expected < 0) expected = random.expected(cursor, false);
        require(random.choose(cursor, filter) == expected, "sector ordering");
    }
}

struct Batch {
    RncStreamItem items[20]{};
    int32_t ids[16]{}, offsets[16]{}, count{}, committed{};
    int32_t blocked = -1;

    static int inspect(void* state, int32_t id, RncStreamItem* out) {
        auto& b = *static_cast<Batch*>(state);
        require(id == b.committed && id < b.count, "inspection sees previous commit");
        *out = b.items[id];
        return id != b.blocked;
    }

    static int32_t commit(void* state, int32_t id) {
        auto& b = *static_cast<Batch*>(state);
        require(b.ids[id] == id && b.committed == id, "commit follows slot reservation");
        return ++b.committed < b.count ? b.committed : -1;
    }

    int run(uint32_t capacity, uint32_t slots = 4, uint32_t mask = 0xff000000u) {
        committed = 0;
        RncStreamChannel window{ids, offsets, slots, capacity, capacity * 2, mask};
        const int result = RncStreamCoalesce(&window, count ? 0 : -1, items[0].sector, this, inspect, commit);
        uint32_t sum = 0;
        for (int32_t i = 0; i < committed; ++i) {
            require(ids[i] == i && uint32_t(offsets[i]) == sum, "committed offsets");
            sum += items[i].sectors;
        }
        for (uint32_t i = uint32_t(committed); i < slots; ++i)
            require(ids[i] == -1, "unused channel slots cleared");
        require(uint32_t(result) == sum, "sector total");
        return result;
    }
};

void coalescing() {
    Batch b;
    require(b.run(20) == 0, "empty list");
    for (uint32_t i = 0; i < 20; ++i) b.items[i] = {100 + i * 2, 2, 0};
    b.count = 20;
    require(b.run(100) == 8 && b.run(100,16) == 32, "native channel widths");
    require(b.run(6) == 6 && b.run(5) == 4, "buffer cap");
    require(b.run(1) == 2, "first entry occupies both buffers");
    b.blocked = 1;
    require(b.run(100) == 2, "stop at unready dependency");
    b.blocked = -1;
    b.items[0].flags = b.items[1].flags = RNC_STREAM_PED;
    require(b.run(100) == 2, "one pedestrian");
    b.items[0].flags = b.items[1].flags = RNC_STREAM_LARGE;
    require(b.run(100) == 2, "large resource exclusion");
    b.items[1].flags |= RNC_STREAM_ALLOW_LARGE;
    b.items[2].flags = RNC_STREAM_LARGE;
    require(b.run(100) == 4, "animation exception does not clear large exclusion");
    b.items[0] = {0xfffffe,2,0};
    b.items[1] = {0x1000000,2,0};
    require(b.run(100) == 2 && b.run(100,4,0) == 4, "packed image boundary");
    b.items[0] = {UINT32_MAX - 1,2,0};
    b.items[1] = {0,2,0};
    require(b.run(100,4,0) == 2, "wrapped address cannot join read");
    b.items[0] = {100,2,0};
    b.items[1] = {103,2,0};
    require(b.run(100) == 2, "displaced neighbour stays queued");
    b.items[0] = {100,201,0};
    require(b.run(100) == 0, "entry exceeds both buffers");
    b.items[0] = {100,0,0};
    require(b.run(100) == 0, "zero-sized entry");
}
} // namespace

int main() {
    sectors();
    selection();
    coalescing();
    std::puts("Streaming: 25000 sector and 25000 queue comparisons and channel tests passed");
}
