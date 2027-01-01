#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Restart repositions the native queue iterator. Each visit advances it
// before evaluating dependencies, which may themselves modify the queue.
// Return -1 for end of list or -2 for a deferred / empty entry.
typedef int32_t (*RncStreamVisit)(void* state, int restart, int priorityOnly, uint32_t* sector);

int32_t RncStreamChoose(uint32_t cursor, int usePriority, int32_t* priorityCount,
                        void* state, RncStreamVisit visit);

enum {
    RNC_STREAM_PED = 1,
    RNC_STREAM_LARGE = 2,
    // Some eligible resources mark a read large without blocking on earlier large entries.
    RNC_STREAM_ALLOW_LARGE = 4
};

typedef struct RncStreamItem {
    uint32_t sector, sectors, flags;
} RncStreamItem;

// Inspection checks live dependencies. Commit detaches the accepted request,
// updates priority references and returns its successor in archive order.
typedef int (*RncStreamInspect)(void* state, int32_t id, RncStreamItem* item);
typedef int32_t (*RncStreamCommit)(void* state, int32_t id);

typedef struct RncStreamChannel {
    int32_t* ids;
    int32_t* offsets;
    uint32_t slots;
    uint32_t capacity;       // Ordinary per-channel sector budget.
    uint32_t firstCapacity;  // Available after reserving a second buffer, if any.
    uint32_t imageMask;      // Packed image identifier bits, zero for linear addresses.
} RncStreamChannel;

int32_t RncStreamCoalesce(RncStreamChannel* channel, int32_t firstId, uint32_t firstSector,
                          void* state, RncStreamInspect inspect, RncStreamCommit commit);

#ifdef __cplusplus
}

// Reject the outer sector before touching model, clock or LOD data. Keep
// the native open edges and pass the exact squared distance to the LOD test.
struct RncStreamArea {
    float x, y, lowX, lowY, highX, highY, radiusSquared;
    bool measure(float px, float py, float& distanceSquared) const {
        if (!(lowX < px && px < highX && lowY < py && py < highY)) return false;
        const float dx = x - px;
        const float dy = y - py;
        distanceSquared = dx * dx + dy * dy;
        return distanceSquared < radiusSquared;
    }
};
#endif
