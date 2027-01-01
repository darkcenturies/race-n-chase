#include "Visibility.h"
#include "CoreTrace.h"

extern "C" int RncVisibilitySphere(const RncVisibilityFrustum* view,
                                    float x, float y, float z, float radius)
{
    RncCoreHit(3);
    // Strict rejection keeps objects tangent to a plane visible.
    if (y + radius < view->nearY || y - radius > view->farY) return 0;
    if (x * view->leftX + y * view->leftY > radius) return 0;
    if (x * view->rightX + y * view->rightY > radius) return 0;
    if (y * view->bottomY + z * view->bottomZ > radius) return 0;
    if (y * view->topY + z * view->topZ > radius) return 0;
    return 1;
}

extern "C" int RncVisibilityBox(const RncVisibilityFrustum* view,
                                 const RncVisibilityPoint corners[8])
{
    RncCoreHit(3);
    // The classic box test deliberately ignores the vertical planes.
    // Reject only if all eight corners lie outside the same plane.
    unsigned common = 15;
    for (unsigned i = 0; i < 8; ++i) {
        const auto& p = corners[i];
        unsigned mask = (p.y < view->nearY ? 1u : 0u) | (p.y > view->farY ? 2u : 0u);
        if (p.x * view->leftX + p.y * view->leftY > 0) mask |= 4;
        if (p.x * view->rightX + p.y * view->rightY > 0) mask |= 8;
        common &= mask;
        if (!common) return 1;
    }
    return 0;
}
