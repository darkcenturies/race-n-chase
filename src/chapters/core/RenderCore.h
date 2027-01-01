#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Each backend owns its intrusive nodes, payloads, and both sentinel links.
// moveAfter unlinks a live node and splices it after the specified predecessor.
typedef struct RncRenderOps {
    void* (*next)(void* node);
    float (*depth)(void* node);
    void (*moveAfter)(void* node, void* predecessor);
} RncRenderOps;

void RncRenderOrder(void* head, void* tail, const RncRenderOps* ops);

#ifdef __cplusplus
}
#endif
