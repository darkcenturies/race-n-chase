#pragma once

// Camera-space coordinates, with positive Y forward. The side planes
// contain XY coefficients and the vertical planes contain YZ coefficients.
typedef struct RncVisibilityFrustum {
    float nearY, farY;
    float leftX, leftY, rightX, rightY;
    float bottomY, bottomZ, topY, topZ;
} RncVisibilityFrustum;

typedef struct RncVisibilityPoint {
    float x, y, z;
} RncVisibilityPoint;

#ifdef __cplusplus
extern "C" {
#endif

int RncVisibilitySphere(const RncVisibilityFrustum* view, float x, float y, float z, float radius);
int RncVisibilityBox(const RncVisibilityFrustum* view, const RncVisibilityPoint corners[8]);

#ifdef __cplusplus
}
#endif
