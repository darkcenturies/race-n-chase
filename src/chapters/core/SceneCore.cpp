#include "SceneCore.h"
#include "CoreTrace.h"
#include <bit>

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
