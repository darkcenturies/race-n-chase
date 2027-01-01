#include "StreamingCore.h"
#include "CoreTrace.h"

extern "C" int32_t RncStreamChoose(uint32_t cursor, int usePriority, int32_t* priorityCount,
                                    void* state, RncStreamVisit visit) {
    RncCoreHit(8);
    // Keep the first match on ties. The queue is live, so don't snapshot it
    // or short-circuit: later entries may requeue dependencies or retire.
    bool retried = false;
    for (;;) {
        int32_t first = -1, next = -1;
        uint32_t lowest = UINT32_MAX, closest = UINT32_MAX;
        for (int restart = 1;; restart = 0) {
            uint32_t sector = 0;
            const auto id = visit(state, restart, usePriority && *priorityCount != 0, &sector);
            if (id == -1) break;
            if (id < 0) continue;
            if (sector < lowest) {
                first = id;
                lowest = sector;
            }
            if (sector >= cursor && sector < closest) {
                next = id;
                closest = sector;
            }
        }
        if (next != -1) return next;
        if (first != -1 || *priorityCount == 0 || retried) return first;

        // A blocked priority group must not starve ordinary dependencies.
        // If a callback enqueues new work even during the unrestricted scan,
        // leave it for the next turn instead of retrying indefinitely.
        *priorityCount = 0;
        usePriority = 0;
        retried = true;
    }
}

extern "C" int32_t RncStreamCoalesce(RncStreamChannel* channel, int32_t firstId, uint32_t firstSector,
                                      void* state, RncStreamInspect inspect, RncStreamCommit commit) {
    RncCoreHit(8);
    uint32_t total = 0, used = 0, restrictions = 0;
    int32_t id = firstId;
    while (used < channel->slots && id >= 0) {
        RncStreamItem item{};
        if (!inspect(state, id, &item) || !item.sectors) break;
        // A mod may replace a single member and displace it from its neighbours.
        if (total > UINT32_MAX - firstSector || item.sector != firstSector + total ||
            ((item.sector ^ firstSector) & channel->imageMask)) break;
        if ((restrictions & item.flags & RNC_STREAM_PED) ||
            ((restrictions & item.flags & RNC_STREAM_LARGE) && !(item.flags & RNC_STREAM_ALLOW_LARGE)))
            break;
        const uint32_t limit = used ? channel->capacity : channel->firstCapacity;
        if (total > limit || item.sectors > limit - total || item.sectors > INT32_MAX - total)
            break;

        channel->ids[used] = id;
        channel->offsets[used++] = static_cast<int32_t>(total);
        total += item.sectors;
        restrictions |= item.flags;
        id = commit(state, id);
    }
    for (; used < channel->slots; ++used) channel->ids[used] = -1;
    return static_cast<int32_t>(total);
}
