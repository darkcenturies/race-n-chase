#include "OcclusionCore.h"
#include <cmath>
#include <limits>
#include <random>

int main()
{
    const float s = std::sqrt(0.5f);
    const RncVisibilityFrustum view{1, 100, -s,-s, s,-s, -s,-s, -s,s};
    RncVisibilityPoint n{};
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    for (float x : {-1.f,1.f}) for (float z : {-1.f,1.f}) {
        // Both individual side distances are below one radius.
        if (!RncOcclusionCorner(&view, {x*11.32f,10,z*11.32f}, 1, &n)) return 1;
        if (!(x*n.x > 0 && z*n.z > 0 && n.y < 0)) return 2;
        if (RncOcclusionCorner(&view, {x*11.f,10,z*11.f}, 1, &n)) return 3;
        const float tangent = 10 + std::sqrt(1.5f);
        if (RncOcclusionCorner(&view, {x*tangent,10,z*tangent}, 1, &n)) return 4;
    }
    if (RncOcclusionCorner(&view, {3.32f,2,3.32f}, 1, &n) ||
        RncOcclusionCorner(&view, {100.32f,99,100.32f}, 1, &n) ||
        RncOcclusionCorner(&view, {nan,10,11.32f}, 1, &n) ||
        RncOcclusionCorner(&view, {11.32f,10,11.32f}, inf, &n) ||
        RncOcclusionCorner(nullptr, {}, 1, &n)) return 5;

    // Construct spheres containing a known visible point.
    std::mt19937 rng(173);
    std::uniform_real_distribution<float> sample(-1,1);
    for (int i = 0; i < 50000; ++i) {
        const float y = 40 + 35*sample(rng);
        const float dx = sample(rng), dy = sample(rng), dz = sample(rng);
        const float r = std::sqrt(dx*dx+dy*dy+dz*dz);
        const RncVisibilityPoint p{y*sample(rng)+dx,y+dy,y*sample(rng)+dz};
        if (RncOcclusionCorner(&view,p,r,&n)) return 6;
    }
    RncOcclusionEdge box[] = {{0,0,0,1},{0,10,1,0},{10,10,0,-1},{10,0,-1,0}};
    if (!RncOcclusionCovered(box,4,5,5,4)) return 7;
    if (RncOcclusionCovered(box,4,5,5,5) || RncOcclusionCovered(box,4,1,2,2) ||
        RncOcclusionCovered(box,4,0,0,0) || RncOcclusionCovered(box,4,-1,5,0) ||
        RncOcclusionCovered(box,4,nan,5,0) || RncOcclusionCovered(box,4,5,5,-1) ||
        RncOcclusionCovered(box,0,5,5,1) || RncOcclusionCovered(box,7,5,5,1) ||
        RncOcclusionCovered(nullptr,4,5,5,1)) return 8;
    box[0].dy = 2;
    if (RncOcclusionCovered(box,4,1,5,1.5f)) return 9;
    box[0].dy = 0;
    if (RncOcclusionCovered(box,4,5,5,0)) return 10;
    box[0].dy = inf;
    if (RncOcclusionCovered(box,4,5,5,0)) return 11;
    return 0;
}
