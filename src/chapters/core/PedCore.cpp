#include "PedCore.h"
#include "CoreTrace.h"

extern "C" float RncPedHeadingDelta(float current, float target) {
    RncCoreHit(17);
    constexpr float pi = 3.14159265358979323846f;
    if (current + pi < target) target -= 2 * pi;
    else if (current - pi > target) target += 2 * pi;
    return target - current;
}

extern "C" int RncPedSteer(float* current, float delta, float limit, float inRangeFraction) {
    RncCoreHit(17);
    if (delta > limit) {
        *current += limit;
        return 1;
    }
    if (delta < -limit) {
        *current -= limit;
        return -1;
    }
    *current += delta * inRangeFraction;
    return 0;
}

namespace {
// The midpoint and equal-distance swaps affect which pedestrians survive
// truncation. Recurse only into the smaller partition to bound stack depth.
void order(const RncPedList& ops, void* state, int first, int last) {
    while (first < last) {
        const float pivot = ops.distance(state, first + (last - first) / 2);
        int i = first, j = last;
        while (i <= j) {
            while (ops.distance(state, i) < pivot) ++i;
            while (ops.distance(state, j) > pivot) --j;
            if (i <= j) {
                ops.exchange(state, i, j);
                ++i;
                --j;
            }
        }
        if (j - first < last - i) {
            order(ops, state, first, j);
            first = i;
        } else {
            order(ops, state, i, last);
            last = j;
        }
    }
}
}

extern "C" void RncPedSort(const RncPedList* ops, void* state, int first, int last) {
    RncCoreHit(17);
    if (first >= 0 && first < last) order(*ops, state, first, last);
}

extern "C" int RncPedInsert(float* distances, int count, int capacity, float distance) {
    RncCoreHit(17);
    if (count < 0 || count > capacity) return -1;
    int slot = 0;
    while (slot < count && !(distance < distances[slot])) ++slot;
    if (slot == capacity) return -1;
    for (int i = count < capacity ? count : capacity - 1; i > slot; --i)
        distances[i] = distances[i - 1];
    distances[slot] = distance;
    return slot;
}
