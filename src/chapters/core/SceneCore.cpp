#include "SceneCore.h"
#include "CoreTrace.h"
#include <bit>
#include <cstring>
#include <cstddef>

// Copy only the live prefix. A nested scan can evict a cached plan while
// the outer callback is running, so readers must own their own rows.
extern "C" int RncSectorBegin(const RncSectorCache* cache, RncSectorPlan* dst,
                              const void* points, int count) {
    dst->points = dst->count = 0;
    if (!points || count < 3 || count > RNC_PLAN_POINTS) return 0;
    const auto bytes = 2 * sizeof(float) * count;
    for (const auto& entry : cache->plans) {
        if (entry.points == unsigned(count) && !std::memcmp(entry.polygon, points, bytes)) {
            dst->count = entry.count;
            std::memcpy(dst->rows, entry.rows, entry.count * sizeof(RncSectorRow));
            RncCoreHit(23);
            return 1;
        }
    }
    dst->points = unsigned(count);
    std::memcpy(dst->polygon, points, bytes);
    return 0;
}

extern "C" void RncSectorCommit(RncSectorCache* cache, const RncSectorPlan* plan) {
    if (!plan->points || plan->points > RNC_PLAN_POINTS || plan->count > RNC_PLAN_ROWS) return;
    auto& slot = cache->plans[cache->next++ % RNC_PLAN_COUNT];
    slot.points = plan->points;
    slot.count = plan->count;
    std::memcpy(slot.polygon, plan->polygon, 2 * slot.points * sizeof(float));
    std::memcpy(slot.rows, plan->rows, slot.count * sizeof(RncSectorRow));
}

// Form adjacent runs without reordering. Traverse the world ranges from the
// opposite end so both passes keep their native order and share one buffer.
extern "C" void RncSceneBuild(RncSceneBlock* dest, const uint64_t* roads, int count) {
    RncCoreHit(19);
    while (count > 0) {
        const int n = count < RNC_SCENE_BLOCK ? count : RNC_SCENE_BLOCK;
        const uint64_t mask = *roads++;
        if (dest->count == n && dest->roads == mask) {
            RncCoreHit(20);
        } else {
            dest->count = n;
            dest->roads = mask;
            dest->worldBatches = dest->roadBatches = 0;
            int first = 0;
            while (first < n) {
                const bool road = ((mask >> first) & 1) != 0;
                const auto different = (road ? ~mask : mask) >> first;
                const int next = first + std::countr_zero(different);
                const int end = next < n ? next : n;
                const int slot = road ? dest->roadBatches++ : RNC_SCENE_BLOCK - ++dest->worldBatches;
                dest->batches[slot] = {static_cast<uint8_t>(first), static_cast<uint8_t>(end)};
                first = end;
            }
        }
        ++dest;
        count -= n;
    }
}
