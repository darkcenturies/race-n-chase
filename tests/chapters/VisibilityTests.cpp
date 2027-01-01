#include "Visibility.h"
#include <array>
#include <cmath>
#include <random>

namespace {
using Point = RncVisibilityPoint;
using Frustum = RncVisibilityFrustum;
using Box = std::array<Point, 8>;

// Compare the shared early exits with all six signed plane tests.
bool referenceSphere(const Frustum& f, Point p, float r)
{
    return p.y + r >= f.nearY && p.y - r <= f.farY &&
           p.x * f.leftX + p.y * f.leftY <= r &&
           p.x * f.rightX + p.y * f.rightY <= r &&
           p.y * f.bottomY + p.z * f.bottomZ <= r &&
           p.y * f.topY + p.z * f.topZ <= r;
}

bool referenceBox(const Frustum& f, const Box& box)
{
    int outside[4]{};
    for (auto p : box) {
        outside[0] += p.y < f.nearY;
        outside[1] += p.y > f.farY;
        outside[2] += p.x * f.leftX + p.y * f.leftY > 0;
        outside[3] += p.x * f.rightX + p.y * f.rightY > 0;
    }
    for (int count : outside)
        if (count == 8) return false;
    return true;
}
} // namespace

int main()
{
    Frustum f{1, 100, -1, -1, 1, -1, -1, -1, -1, 1};
    if (!RncVisibilitySphere(&f, 0, 0, 0, 1) || !RncVisibilitySphere(&f, 0, 101, 0, 1)) return 1;
    if (RncVisibilitySphere(&f, 0, 0, 0, 0) || RncVisibilitySphere(&f, 0, 102, 0, 1)) return 2;
    if (!RncVisibilitySphere(&f, 5, 5, 5, 0) || RncVisibilitySphere(&f, 5, 5, 6, 0)) return 3;
    Box corners{};
    corners.fill({-6, 5, 300});
    if (RncVisibilityBox(&f, corners.data())) return 4;
    // No corner is inside, but no single plane excludes every corner.
    corners[7].x = 6;
    if (!RncVisibilityBox(&f, corners.data())) return 5;
    corners.fill({0, 5, 300});
    if (!RncVisibilityBox(&f, corners.data())) return 6;
    std::mt19937 engine(872);
    std::uniform_real_distribution<float> coordinate(-150.f, 150.f);
    std::uniform_real_distribution<float> coefficient(-1.f, 1.f);
    for (unsigned i = 0; i < 50000; ++i) {
        const auto axis = [&] { return coefficient(engine); };
        f = {float(i % 3), 10.f + i % 100, axis(), axis(), axis(), axis(),
             axis(), axis(), axis(), axis()};
        for (auto& p : corners) p = {coordinate(engine), coordinate(engine), coordinate(engine)};
        const auto p = corners.front();
        const float r = i % 2 ? std::abs(coordinate(engine)) : 0.f;
        if (RncVisibilitySphere(&f, p.x, p.y, p.z, r) != int(referenceSphere(f, p, r))) return 7;
        if (RncVisibilityBox(&f, corners.data()) != int(referenceBox(f, corners))) return 8;
    }
}
