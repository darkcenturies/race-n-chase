#pragma once
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace rnc { namespace chapters {

struct Point { float x, y, z; };

// Static world-space geometry. One grid per mounted world.
class Walk {
public:
    Walk(float bodyRadius, float bodyHeight, float stepHeight, float maxSlope, float spawnRange);
    void clear();
    void triangle(Point a, Point b, Point c);
    bool place(Point& feet) const;
    // Horizontal velocity in world units per second, elapsed time in seconds.
    void move(Point& feet, float dx, float dy, float dt) const;

private:
    float radius, height, step, reach, slopeSquared;
    struct Face {
        Point a, b, c;
    };
    struct Cell {
        std::vector<std::uint32_t> floors, walls;
    };
    std::vector<Face> faces;
    std::unordered_map<std::uint64_t, Cell> grid;
    Cell large;

    bool support(Point& target, bool spawn) const;
    bool attempt(Point& feet, float dx, float dy, bool spawn, Point& normal) const;
};

} }
