#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// The caller seeds bucket zero with the destination. The native graph owns
// the nodes, the links, and the list of distances to reset after traceback.
typedef struct RncRouteOps {
    void* (*first)(void* state, int bucket);
    void* (*next)(void* node);
    int (*goal)(void* state, void* node);
    int (*degree)(void* node);
    int (*distance)(void* node);
    void* (*edge)(void* state, void* node, int index, int* cost);
    void (*unlinkNode)(void* state, void* node);
    int (*enqueue)(void* state, void* node, int distance, int firstVisit);
    int (*stop)(void* state, int roughDistance);
} RncRouteOps;

int RncRouteSearch(const RncRouteOps* ops, void* state, int buckets, int unreached, int goals);
void RncRouteVelocity(float ax, float ay, float bx, float by, float blend,
                      float scale, float seconds, float* vx, float* vy);

#ifdef __cplusplus
}
#endif
