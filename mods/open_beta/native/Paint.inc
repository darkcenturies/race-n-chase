#include <vector>

// The E3 Space was exported with uniform purple paint. Use the existing
// Blista carcols pairs, including the repeated green pair and mission colors.
namespace BetaSpace {
struct Parts {
    int purple = 0, trim = 0;
    bool incompatible = false;
    bool edit = false;
};

static RpAtomic *visit(RpAtomic *atomic, void *data)
{
    auto &parts = *static_cast<Parts *>(data);
    auto *g = api->geometry(atomic);
    const char *part = api->name(atomic);
    // The car callback discards _lo parts. Count every remaining paint slot
    // including the distant _vlo model and both damage states.
    if (!part || strstr(part, "_lo")) return atomic;
    if (!g || g->instData || (g->flags & rw::Geometry::NATIVE) ||
        !g->numTexCoordSets || !g->texCoords[0] || !g->triangles) {
        parts.incompatible = true;
        return atomic;
    }
    const int count = g->matList.numMaterials;
    for (int j = 0; j < count; ++j) {
        auto *m = g->matList.materials[j];
        const auto c = m->color;
        if ((c.red == 60 && c.green == 255 && !c.blue) ||
            (c.red == 255 && !c.green && c.blue == 175)) parts.incompatible = true;
        if (!m->texture && c.red == 45 && c.green == 22 && c.blue == 128 && c.alpha == 255) {
            ++parts.purple;
            if (parts.edit) m->color = {60,255,0,255};
        }
        if (!m->texture || c.alpha != 255 || _stricmp(m->texture->name, "allcolor")) continue;
        // Only the gray lower-body patch. Opaque seals and interiors use
        // black at the opposite end of the same sheet. Glass is translucent.
        std::vector<int> lower;
        for (int i = 0; i < g->numTriangles; ++i) {
            const auto &t = g->triangles[i];
            if (t.matId != j) continue;
            bool gray = true;
            for (auto v : t.v) {
                const auto p = g->texCoords[0][v];
                gray &= p.u-floorf(p.u) < .125f && p.v-floorf(p.v) >= .875f;
            }
            if (gray) lower.push_back(i);
        }
        if (lower.empty()) continue;
        ++parts.trim;
        if (!parts.edit) continue;
        auto *trim = api->cloneMaterial(m);
        if (!trim) continue;
        api->assign(trim, nil);
        trim->color = {255,0,175,255};
        const int slot = api->append(g,trim);
        api->dropMaterial(trim);
        if (slot < 0) continue;
        api->lock(g,rw::Geometry::LOCKPOLYGONS);
        for (int i : lower) g->triangles[i].matId = slot;
        // Keep the original triangle winding after splitting the material.
        g->flags &= ~rw::Geometry::TRISTRIP;
        api->unlock(g);
    }
    return atomic;
}

static void apply(RpClump *clump)
{
    Parts p;
    api->visit(clump, visit, &p);
    if (p.incompatible || p.purple != 18 || p.trim != 14 ||
        p.purple >= api->primaryLimit || p.trim >= api->secondaryLimit) return;
    p.edit = true;
    api->visit(clump, visit, &p);
}
}
