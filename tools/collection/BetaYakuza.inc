namespace BetaYakuza {
static bool secondary(const RpMaterial *m)
{
    const auto &c = m->color;
    return c.red == 255 && !c.green && c.blue == 175 && c.alpha == 255;
}

struct Trim {
    RpMaterial *front = nil, *rear = nil;
    int count = 0;
};

static RpAtomic *survey(RpAtomic *a, void *data)
{
    auto &trim = *static_cast<Trim *>(data);
    auto *g = RpAtomicGetGeometry(a);
    const char *part = GetFrameNodeName(RpAtomicGetFrame(a));
    if (!part || !g) return a;
    for (int i = 0; i < g->matList.numMaterials; ++i) {
        auto *m = g->matList.materials[i];
        if (!secondary(m)) continue;
        ++trim.count;
        if (!strcmp(part, "bonnet_hi_dam")) trim.front = m;
        if (!strcmp(part, "boot_hi_dam")) trim.rear = m;
    }
    return a;
}

static RpAtomic *restore(RpAtomic *a, void *data)
{
    const auto &trim = *static_cast<Trim *>(data);
    auto *g = RpAtomicGetGeometry(a);
    const char *part = GetFrameNodeName(RpAtomicGetFrame(a));
    if (!part || !g || g->instData || !g->triangles || (g->flags & rw::Geometry::NATIVE)) return a;
    const bool door = !strcmp(part, "door_lf_hi_ok") || !strcmp(part, "door_rf_hi_ok");
    const bool bonnet = !strcmp(part, "bonnet_hi_ok");
    const bool boot = !strcmp(part, "boot_hi_ok");
    if (!door && !bonnet && !boot) return a;
    const int slot = door ? 3 : bonnet ? 1 : 0;
    if (g->matList.numMaterials <= slot) return a;
    auto *m = g->matList.materials[slot];
    if (!m->texture || CGeneral::faststricmp(RwTextureGetName(m->texture), "yakuzabodyc64")) return a;
    if (door) {
        // On stock doors the ten handle faces share a material with four mirror
        // faces. The flat paint pack already assigns the handles to slot zero.
        if (g->numVertices != 84 || g->numTriangles != 62 || !secondary(g->matList.materials[0])) return a;
        for (int i = 16; i <= 25; ++i) {
            if (g->triangles[i].matId != slot) return a;
            for (auto v : g->triangles[i].v) if (v < 52 || v > 72) return a;
        }
        g->lock(rw::Geometry::LOCKPOLYGONS);
        for (int i = 16; i <= 25; ++i) g->triangles[i].matId = 0;
        g->unlock();
    } else {
        auto *donor = bonnet ? trim.front : trim.rear;
        if (!donor || g->numTriangles != (bonnet ? 26 : 118)) return a;
        int faces = 0;
        for (int i = 0; i < g->numTriangles; ++i) if (g->triangles[i].matId == slot) ++faces;
        if (faces != 4) return a;
        RpMaterialSetTexture(m, donor->texture);
        RpMaterialSetColor(m, &donor->color);
        m->surfaceProps = donor->surfaceProps;
    }
    return a;
}

static void apply(RpClump *clump)
{
    Trim trim;
    RpClumpForAllAtomics(clump, survey, &trim);
    if (trim.count + 2 < NUM_SECOND_MATERIALS)
        RpClumpForAllAtomics(clump, restore, &trim);
}
}
