// Streamed clumps still have CPU triangles here. Keep face and material boundaries,
// including split UVs on the same panel. Work is local to each atomic, before upload.
#include <vector>
#include <map>
#include <array>
#include <algorithm>

namespace {
struct ShellFace {
    CVector direction;
    float area;
};

void WeightCarShell(RpAtomic *atomic)
{
    auto *geo = RpAtomicGetGeometry(atomic);
    if (!geo || geo->instData || !geo->triangles || geo->numMorphTargets != 1 ||
        !geo->morphTargets || !geo->morphTargets->normals || !geo->morphTargets->vertices ||
        (geo->flags & rw::Geometry::NATIVE))
        return;
    const char *part = GetFrameNodeName(RpAtomicGetFrame(atomic));
    if (!part || strstr(part, "wheel") || strstr(part, "glass") || strstr(part, "windscreen"))
        return;

    using Point = std::array<float, 3>;
    struct Corner { int vertex, face; };
    std::map<Point, std::vector<Corner>> adjacent;
    auto *points = geo->morphTargets->vertices;
    auto *normals = geo->morphTargets->normals;
    auto read = [](rw::V3d v) { return CVector(v.x, v.y, v.z); };
    auto key = [&](int v) { return Point{points[v].x, points[v].y, points[v].z}; };
    std::vector<ShellFace> faces(geo->numTriangles);
    std::vector<CVector> original(geo->numVertices);
    for (int i = 0; i < geo->numVertices; ++i)
        original[i] = read(normals[i]);

    for (int i = 0; i < geo->numTriangles; ++i) {
        const auto &tri = geo->triangles[i];
        const auto *v = tri.v;
        if (tri.matId >= geo->matList.numMaterials || v[0] >= geo->numVertices ||
            v[1] >= geo->numVertices || v[2] >= geo->numVertices)
            return;
        CVector a = read(points[v[0]]);
        auto areaNormal = CrossProduct(read(points[v[1]]) - a, read(points[v[2]]) - a);
        float area = areaNormal.Magnitude();
        if (area < 1.e-7f)
            continue;
        if (DotProduct(areaNormal, original[v[0]] + original[v[1]] + original[v[2]]) < 0.f)
            areaNormal = -areaNormal;
        faces[i] = {areaNormal * (1.f / area), area};
        for (auto index : tri.v)
            adjacent[key(index)].push_back({index, i});
    }
    for (auto &entry : adjacent) {
        const auto &corners = entry.second;
        for (const auto &root : corners) {
            int v = root.vertex, base = root.face;
            const auto id = geo->triangles[base].matId;
            auto *mat = geo->matList.materials[id];
            if (!mat || mat->color.alpha != 255)
                continue;
            bool seam = false;
            for (auto c : corners) {
                if (c.vertex != v) continue;
                if (geo->triangles[c.face].matId != id) seam = true;
                if (faces[c.face].area > faces[base].area) base = c.face;
            }
            // Only visit each vertex from its largest face.
            if (seam || root.face != base) continue;
            CVector sum(0,0,0);
            for (auto c : corners) {
                const auto &tri = geo->triangles[c.face];
                if (tri.matId != id || DotProduct(original[v], original[c.vertex]) < .50f)
                    continue;
                if (DotProduct(faces[c.face].direction, faces[base].direction) < .57f) {
                    if (c.vertex == v) seam = true;
                    continue;
                }
                if (c.vertex != v) {
                    bool sharedEdge = false;
                    for (int x : tri.v)
                        for (int y : geo->triangles[base].v)
                            if (x != c.vertex && y != v && key(x) == key(y))
                                sharedEdge = true;
                    if (!sharedEdge) continue;
                }
                sum += faces[c.face].direction * faces[c.face].area;
            }
            if (seam || sum.MagnitudeSqr() < 1.e-12f) continue;
            sum.Normalise();
            if (DotProduct(sum, original[v]) > .4f) {
                normals[v].x = sum.x;
                normals[v].y = sum.y;
                normals[v].z = sum.z;
            }
        }
    }
}
}
