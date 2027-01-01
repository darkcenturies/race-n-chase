#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Headings have already been normalized by the native angle routine.
float RncPedHeadingDelta(float current, float target);
// Returns the direction of a rate-limited turn, or zero for an in-range step.
int RncPedSteer(float* current, float delta, float limit, float inRangeFraction);

// Keep native object layouts, distance metrics and pointer arrays in the caller.
typedef struct RncPedList {
    float (*distance)(void* state, int index);
    void (*exchange)(void* state, int a, int b);
} RncPedList;
void RncPedSort(const RncPedList* ops, void* state, int first, int last);

// Insert a distance in a bounded nearest-first scan. The caller shifts the
// corresponding entity slots only if the result is nonnegative.
int RncPedInsert(float* distances, int count, int capacity, float distance);

#ifdef __cplusplus
}
#endif
