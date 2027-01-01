#include "RouteCore.h"
#include "CoreTrace.h"

extern "C" int RncRouteSearch(const RncRouteOps* ops, void* state, int buckets,
                              int unreached, int goals)
{
    RncCoreHit(15);
    if (buckets <= 0) return 0;
    int pending = 1;
    int roughDistance = 0;
    int bucket = 0;
    while (goals > 0) {
        // Settle a complete distance bucket, including the rest of the bucket
        // containing the last goal. This matters for equal-length backtracks.
        void* node = ops->first(state, bucket);
        while (node) {
            if (ops->goal(state, node)) --goals;
            const int count = ops->degree(node);
            const int base = ops->distance(node);
            for (int i = 0; i < count; ++i) {
                int cost;
                void* to = ops->edge(state, node, i, &cost);
                if (!to) continue; // filtered by the graph's traversal policy
                const int distance = base + cost;
                const int old = ops->distance(to);
                if (distance >= old) continue;
                if (old == unreached) ++pending;
                else ops->unlinkNode(state, to);
                if (!ops->enqueue(state, to, distance, old == unreached)) return 0;
            }
            // Relaxation may have requeued a successor. Read its link after
            // relaxing, before unlinking the current node.
            void* next = ops->next(node);
            ops->unlinkNode(state, node);
            --pending;
            node = next;
        }
        ++roughDistance;
        if (ops->stop(state, roughDistance)) return 0;
        if (++bucket == buckets) bucket = 0;
        if (!pending && goals > 0) return 0;
    }
    return 1;
}

extern "C" void RncRouteVelocity(float ax, float ay, float bx, float by, float blend,
                                 float scale, float seconds, float* vx, float* vy)
{
    RncCoreHit(15);
    *vx = (ax * (1.0f - blend) + bx * blend) * scale / seconds;
    *vy = (ay * (1.0f - blend) + by * blend) * scale / seconds;
}
