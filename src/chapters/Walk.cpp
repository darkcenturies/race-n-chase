#include "Walk.h"
#include <algorithm>
#include <cmath>

namespace rnc { namespace chapters {
namespace {
constexpr float stride = 0.10f;
constexpr float tile = 8.0f;

bool valid(Point p) {
    return std::abs(p.x) < 1e6f && std::abs(p.y) < 1e6f && std::abs(p.z) < 1e6f;
}
int cell(float x) { return static_cast<int>(std::floor(x / tile)); }
std::uint64_t key(int x, int y) {
    return (std::uint64_t(std::uint32_t(x)) << 32) | std::uint32_t(y);
}
Point sub(Point a, Point b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
float dot2(Point a, Point b) { return a.x*b.x + a.y*b.y; }
double cross2(Point a, Point b) { return double(a.x)*b.y - double(a.y)*b.x; }

// Intersect a vertical line with a walkable triangle, independent of winding.
bool surface(Point a, Point b, Point c, Point p, float& z) {
    const Point u = sub(b,a), v = sub(c,a), w = sub(p,a);
    const double area = cross2(u,v);
    const double s = cross2(w,v)/area, t = cross2(u,w)/area;
    if (s < -1e-6 || t < -1e-6 || s+t > 1.000001) return false;
    z = static_cast<float>(a.z + s*u.z + t*v.z);
    return true;
}

// Restrict a steep triangle to the body's vertical interval. A bounding box
// alone would block walking under sloping bridges or over short curb faces.
int clip(const Point* in, int n, Point* out, float z, bool above) {
    int count = 0;
    for (int i = 0; i < n; ++i) {
        const Point a = in[i], b = in[(i+1)%n];
        const bool keepA = above ? a.z >= z : a.z <= z;
        const bool keepB = above ? b.z >= z : b.z <= z;
        if (keepA) out[count++] = a;
        if (keepA != keepB) {
            const float t = (z-a.z)/(b.z-a.z);
            out[count++] = {a.x+t*(b.x-a.x), a.y+t*(b.y-a.y), z};
        }
    }
    return count;
}

// Vector from the nearest point of the projected clipped face to p.
// Vertical walls project to segments, so a zero-area polygon is intentional.
Point separation(const Point* poly, int n, Point p) {
    Point result{};
    float best = 1e20f;
    bool left = false, right = false;
    for (int i = 0; i < n; ++i) {
        const Point a = poly[i], edge = sub(poly[(i+1)%n],a), d = sub(p,a);
        const double side = cross2(edge,d);
        left |= side > 0;
        right |= side < 0;
        const float len = dot2(edge,edge);
        const float t = len > 0 ? (std::max)(0.f,(std::min)(1.f,dot2(edge,d)/len)) : 0;
        const Point delta{d.x-t*edge.x, d.y-t*edge.y, 0};
        const float distance = dot2(delta,delta);
        if (distance < best) { best = distance; result = delta; }
    }
    return left != right ? Point{} : result;
}
} // namespace

void Walk::clear() {
    grid.clear();
    faces.clear();
    large = {};
}

Walk::Walk(float bodyRadius, float bodyHeight, float stepHeight, float maxSlope, float spawnRange)
    : radius(bodyRadius), height(bodyHeight), step(stepHeight), reach(spawnRange) {
    const float gradient = std::tan(maxSlope * 3.14159265f / 180.f);
    slopeSquared = gradient * gradient;
}

void Walk::triangle(Point a, Point b, Point c) {
    if (!valid(a) || !valid(b) || !valid(c)) return;
    const Point u = sub(b,a), v = sub(c,a);
    const double x = double(u.y)*v.z - double(u.z)*v.y;
    const double y = double(u.z)*v.x - double(u.x)*v.z;
    const double z = cross2(u,v);
    if (x*x+y*y+z*z < 1e-16) return;
    const bool floor = z*z*slopeSquared >= x*x+y*y;
    const auto index = static_cast<std::uint32_t>(faces.size());
    faces.push_back({a,b,c});
    auto add = [&](Cell& entry) { (floor ? entry.floors : entry.walls).push_back(index); };
    const float pad = floor ? 0.f : radius;
    const int x0 = cell((std::min)({a.x,b.x,c.x})-pad);
    const int x1 = cell((std::max)({a.x,b.x,c.x})+pad);
    const int y0 = cell((std::min)({a.y,b.y,c.y})-pad);
    const int y1 = cell((std::max)({a.y,b.y,c.y})+pad);
    if (std::int64_t(x1-x0+1)*(y1-y0+1) > 1024) {
        add(large);
        return;
    }
    for (int i = x0; i <= x1; ++i)
        for (int j = y0; j <= y1; ++j) add(grid[key(i,j)]);
}

bool Walk::support(Point& target, bool spawn) const {
    const auto it = grid.find(key(cell(target.x),cell(target.y)));
    float chosen = target.z;
    bool found = false;
    std::vector<float> layers;
    auto scan = [&](const Cell& entry, bool checkHead) {
        for (auto index : entry.floors) {
            const auto& f = faces[index];
            float z;
            if (!surface(f.a,f.b,f.c,target,z)) continue;
            if (spawn) {
                layers.push_back(z);
            } else if (checkHead) {
                if (z > chosen + 0.01f && z < chosen + height) return false;
            } else if (std::abs(z-target.z) <= step + 0.0001f && (!found || z > chosen)) {
                found = true;
                chosen = z;
            }
        }
        return true;
    };
    for (bool head : {false,true}) {
        if (it != grid.end() && !scan(it->second,head)) return false;
        if (!scan(large,head)) return false;
        if (spawn) {
            // Choose the closest layer that has room to stand, including
            // stacked roads and decorative surfaces just above the ground.
            std::sort(layers.begin(), layers.end());
            for (float z : layers) {
                const float distance = std::abs(z-target.z);
                if (distance > reach || (found && distance >= std::abs(chosen-target.z))) continue;
                auto next = std::upper_bound(layers.begin(),layers.end(),z+0.01f);
                if (next != layers.end() && *next < z+height) continue;
                chosen = z;
                found = true;
            }
            if (!found) return false;
            break;
        }
        if (!found) return false;
    }
    target.z = chosen;
    return true;
}

bool Walk::attempt(Point& feet, float dx, float dy, bool spawn, Point& normal) const {
    Point p{feet.x+dx, feet.y+dy, feet.z};
    if (!support(p,spawn)) return false;
    const auto it = grid.find(key(cell(p.x),cell(p.y)));
    auto clearBody = [&](const Cell& entry) {
        for (auto index : entry.walls) {
            const auto& f = faces[index];
            if ((std::min)({f.a.x,f.b.x,f.c.x}) > p.x + radius ||
                (std::max)({f.a.x,f.b.x,f.c.x}) < p.x - radius ||
                (std::min)({f.a.y,f.b.y,f.c.y}) > p.y + radius ||
                (std::max)({f.a.y,f.b.y,f.c.y}) < p.y - radius)
                continue;
            Point poly[6]{f.a,f.b,f.c}, temp[4];
            const int count = clip(poly,3,temp,p.z+step+0.001f,true);
            const int n = clip(temp,count,poly,p.z+height,false);
            if (!n) continue;
            const Point after = separation(poly,n,p);
            const float distance = dot2(after,after);
            if (distance >= radius*radius) continue;
            if (spawn) return false;
            const Point before = separation(poly,n,feet);
            const float old = dot2(before,before);
            if (distance >= old && old > 0) continue;
            if (old > 0) {
                const float length = std::sqrt(old);
                normal = {before.x/length,before.y/length,0};
            }
            return false;
        }
        return true;
    };
    if ((it != grid.end() && !clearBody(it->second)) || !clearBody(large)) return false;
    feet = p;
    return true;
}

bool Walk::place(Point& feet) const {
    if (!valid(feet) || faces.empty()) return false;
    Point normal{};
    if (attempt(feet,0,0,true,normal)) return true;
    // Approximate spawn coordinates can lie inside a facade or between meshes.
    // Search outwards only at spawn. Walking never jumps a missing floor.
    for (int ring = 1; ring*0.5f <= reach; ++ring) {
        const float r = 0.5f*ring;
        for (int i = 0; i < 8*ring; ++i) {
            const float angle = 6.283185307f*i/(8*ring);
            Point candidate = feet;
            if (attempt(candidate,r*std::cos(angle),r*std::sin(angle),true,normal)) {
                const float dz = candidate.z-feet.z;
                if (r*r+dz*dz <= reach*reach) { feet = candidate; return true; }
            }
        }
    }
    return false;
}

void Walk::move(Point& feet, float dx, float dy, float dt) const {
    if (!valid(feet) || !(dt > 0)) return;
    dx *= dt;
    dy *= dt;
    const float length = std::hypot(dx,dy);
    if (!(length > 0 && length <= 128.f)) return;
    const int parts = static_cast<int>(std::ceil(length/stride));
    dx /= parts;
    dy /= parts;
    for (int i = 0; i < parts; ++i) {
        Point normal{};
        if (attempt(feet,dx,dy,false,normal)) continue;
        const float inward = dx*normal.x+dy*normal.y;
        Point unused{};
        if (inward < 0) {
            const float sx = dx-inward*normal.x, sy = dy-inward*normal.y;
            if (sx*sx+sy*sy < 1e-14f || !attempt(feet,sx,sy,false,unused)) break;
        } else if (!(dx && dy && (attempt(feet,dx,0,false,unused) ||
                                  attempt(feet,0,dy,false,unused)))) break;
    }
}
} }
