#include "OcclusionCore.h"
#include "CoreTrace.h"
#include <cmath>
#include <cfloat>

extern "C" int RncOcclusionCorner(const RncVisibilityFrustum* f, RncVisibilityPoint p,
                                  float radius, RncVisibilityPoint* plane)
{
    RncCoreHit(18);
    if (!f || !plane || !(radius > 0) || !(p.y - radius > f->nearY) ||
        !(f->nearY >= 0 && f->nearY < f->farY) || !(p.y + radius < f->farY))
        return 0;
    // Both side planes can intersect a sphere even though their intersection
    // misses it. Their sum is still nonpositive at every visible point.
    const float left = p.x*f->leftX + p.y*f->leftY;
    const float right = p.x*f->rightX + p.y*f->rightY;
    if (left <= 0 && right <= 0) return 0;
    const float bottom = p.y*f->bottomY + p.z*f->bottomZ;
    const float top = p.y*f->topY + p.z*f->topZ;
    if (bottom <= 0 && top <= 0) return 0;
    if (!(left <= radius && right <= radius && bottom <= radius && top <= radius) ||
        !(f->leftX*f->rightX < 0 && f->bottomZ*f->topZ < 0 &&
          f->leftY < 0 && f->rightY < 0 && f->bottomY < 0 && f->topY < 0))
        return 0;
    const RncVisibilityPoint n{left > right ? f->leftX : f->rightX,
        (left > right ? f->leftY : f->rightY) + (bottom > top ? f->bottomY : f->topY),
        bottom > top ? f->bottomZ : f->topZ};
    const double a = double(p.x)*n.x, b = double(p.y)*n.y, c = double(p.z)*n.z;
    const double margin = 32*FLT_EPSILON*(std::abs(a)+std::abs(b)+std::abs(c)+1);
    const double d = a+b+c-margin;
    const double norm2 = double(n.x)*n.x + double(n.y)*n.y + double(n.z)*n.z;
    if (!(d > 0 && d*d > double(radius)*radius*norm2)) return 0;
    *plane = n;
    return 1;
}

extern "C" int RncOcclusionCovered(const RncOcclusionEdge* edges, int count,
                                   float x, float y, float radius)
{
    RncCoreHit(18);
    if (!edges || count <= 0 || count > 6 || !(radius >= 0)) return 0;
    for (int i = 0; i < count; ++i) {
        const auto& e = edges[i];
        const double a = (double(x)-e.x)*e.dy, b = (double(y)-e.y)*e.dx;
        const double margin = 16*FLT_EPSILON*(std::abs(a)+std::abs(b)+1);
        const double d = a-b-margin;
        const double len2 = double(e.dx)*e.dx + double(e.dy)*e.dy;
        // Keep native unit-edge threshold as a lower bound. Never accept
        // a tangent, a degenerate edge or a nonfinite projection.
        if (!(len2 > 0 && d > radius && d*d > double(radius)*radius*len2)) return 0;
    }
    return 1;
}

// Drivers fill these counters asynchronously. The adapter reports them only
// after waiting on the owning frame slot, never while a dispatch is pending.
extern "C" void RncOcclusionResult(unsigned tested, unsigned rejected)
{
    if (!tested || rejected > tested) return;
    RncCoreHit(24);
    if (rejected) RncCoreHit(25);
}
