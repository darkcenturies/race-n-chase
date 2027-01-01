#pragma once
#include <stdint.h>

// Only replay the routing of visible slots. No entity, texture or device
// handle survives between frames. Each bit describes the current occupant.
enum { RNC_SCENE_BLOCK = 64 };
struct RncSceneRange {
    uint8_t first, end;
};
struct RncSceneBlock {
    uint64_t roads;
    int count, roadBatches, worldBatches;
    RncSceneRange batches[RNC_SCENE_BLOCK];
};
#ifdef __cplusplus
extern "C" {
#endif
void RncSceneBuild(RncSceneBlock* dest, const uint64_t* roads, int count);
#ifdef __cplusplus
}
#endif
