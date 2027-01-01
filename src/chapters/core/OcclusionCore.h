#pragma once
#include "Visibility.h"

typedef struct RncOcclusionEdge {
    float x, y, dx, dy;
} RncOcclusionEdge;

#ifdef __cplusplus
extern "C" {
#endif

// Camera-space separating plane through the eye, positive on the hidden side.
// A candidate still requires confirmation against the current draw geometry.
int RncOcclusionCorner(const RncVisibilityFrustum* view, RncVisibilityPoint centre,
                       float radius, RncVisibilityPoint* plane);

void RncOcclusionResult(unsigned tested, unsigned rejected);

// Projected convex silhouette. Depth and face tests belong to the native view.
int RncOcclusionCovered(const RncOcclusionEdge* edges, int count,
                        float x, float y, float radius);

#ifdef __cplusplus
}
#endif
