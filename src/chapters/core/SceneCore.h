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
// Each renderer owns one small ring. Plans store integer rows only. Entity
// lists, scan flags and callbacks are evaluated again on every visit.
enum { RNC_PLAN_POINTS = 8, RNC_PLAN_ROWS = 192, RNC_PLAN_COUNT = 8 };
struct RncSectorRow { int first, last, y; };
struct RncSectorPlan {
    unsigned points, count;
    float polygon[2*RNC_PLAN_POINTS];
    RncSectorRow rows[RNC_PLAN_ROWS];
};
struct RncSectorCache {
    unsigned next;
    RncSectorPlan plans[RNC_PLAN_COUNT];
};
#ifdef __cplusplus
extern "C" {
#endif
int RncSectorBegin(const RncSectorCache*, RncSectorPlan*, const void* points, int count);
void RncSectorCommit(RncSectorCache*, const RncSectorPlan*);
void RncSceneBuild(RncSceneBlock* dest, const uint64_t* roads, int count);
#ifdef __cplusplus
}
#endif
