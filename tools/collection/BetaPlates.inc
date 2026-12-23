#include <algorithm>
#include <vector>

// The vehicle texture dictionary owns neither the shared donor nor the other
// vehicles. Keep one reference until the generic dictionary is released.
namespace BetaPlates {
static RwTexture *source()
{
    const int slot = CTxdStore::FindTxdSlot("generic");
    if (slot < 0 || !CTxdStore::GetSlot(slot) || !CTxdStore::GetSlot(slot)->texDict) return nil;
    auto *shared = CTxdStore::GetSlot(slot)->texDict;
    if (auto *cached = RwTexDictionaryFindNamedTexture(shared, "beta_lc_plate")) return cached;
    // Read the mounted Beta pack, never an Alpha or stock game directory.
    for (auto *file : {"patriot", "pony", "police", "bus", "enforcer", "firetruk"}) {
        char path[320];
        snprintf(path, sizeof(path), "%smodloader/collection-streams/gta3.img/%s.txd",
                 CFileMgr::GetRootDirName(), file);
        auto *stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, path);
        if (!stream) continue;
        auto *dict = RwStreamFindChunk(stream, rwID_TEXDICTIONARY, nil, nil)
            ? RwTexDictionaryGtaStreamRead(stream) : nil;
        RwStreamClose(stream, nil);
        if (!dict) continue;
        auto *tex = RwTexDictionaryFindNamedTexture(dict, "platesa64");
        if (tex && tex->raster && tex->raster->width == 64 && tex->raster->height == 64) {
            RwTextureSetName(tex, "beta_lc_plate");
            // librw moves the texture between dictionaries without changing its reference count.
            RwTexDictionaryAddTexture(shared, tex);
            RwTexDictionaryDestroy(dict);
            return tex;
        }
        RwTexDictionaryDestroy(dict);
    }
    return nil;
}

struct Tile { int x, y; };
static bool tile(RwTexture *texture, Tile &uv)
{
    if (!texture || !texture->raster) return false;
    const char *name = RwTextureGetName(texture);
    const bool taxi = !CGeneral::faststricmp(name, "rdcabbie00");
    const int size = taxi ? 256 : 128;
    if (texture->raster->width != size || texture->raster->height != size) return false;
    if (taxi || !CGeneral::faststricmp(name, "cabbie8bit128")) uv = {112,112};
    else if (!CGeneral::faststricmp(name, "armytruk8bit128") ||
             !CGeneral::faststricmp(name, "flatbed4bit128")) uv = {112,48};
    else if (!CGeneral::faststricmp(name, "cheetah8bit128")) uv = {16,112};
    else if (!CGeneral::faststricmp(name, "stallion8bit128")) uv = {64,16};
    else {
        static const char *const common[] = {
            "banshee8bit128", "columb8bit128", "corpse8bit128", "esperanto8bit128",
            "fbicar8bit128", "hoods8bit128", "infernus8bit128", "kuruma8bit128",
            "landstal8bit128", "linerun8bit128", "mafia8bit128", "moonbeam8bit128",
            "mrwhoop8bit128", "mule8bit128", "peren8bit128", "pony8bit128",
            "rumpo8bit128", "securica8bit128", "sentinel8bit128", "stinger8bit128",
            "stretch8bit128", "trash8bit128", "yakuza8bit128", "yankee8bit128", "yardie8bit128"
        };
        for (auto *atlas : common)
            if (!CGeneral::faststricmp(name, atlas)) { uv = {16,96}; return true; }
        return false;
    }
    return true;
}

// The original UVs can be offset by whole wraps. Only accept triangles
// spanning three distinct corners of the measured plate square.
static int corner(const RwTexCoords &p, Tile tile)
{
    const float x = 128.f * (p.u - floorf(p.u)) - tile.x;
    const float y = 128.f * (p.v - floorf(p.v)) - tile.y;
    if (!(fabsf(x) <= 1 || fabsf(x-16) <= 1) || !(fabsf(y) <= 1 || fabsf(y-16) <= 1)) return -1;
    return (x > 8 ? 1 : 0) | (y > 8 ? 2 : 0);
}

static RpAtomic *map(RpAtomic *atomic, void *)
{
    auto *g = RpAtomicGetGeometry(atomic);
    if (!g || g->instData || (g->flags & rw::Geometry::NATIVE) ||
        !g->numTexCoordSets || !g->texCoords[0] || !g->triangles) return atomic;
    auto *uv = g->texCoords[0];
    const int n = g->matList.numMaterials;
    for (int slot = 0; slot < n; ++slot) {
        auto *mat = g->matList.materials[slot];
        Tile area;
        if (!mat || !tile(mat->texture, area)) continue;
        std::vector<int> faces;
        std::vector<int> corners(g->numVertices, -1);
        int mask = 0;
        for (int i = 0; i < g->numTriangles; ++i) {
            const auto &t = g->triangles[i];
            if (t.matId != slot) continue;
            int bits = 0;
            for (auto v : t.v) {
                int k = corner(uv[v], area);
                if (k < 0 || (bits & (1 << k))) { bits = 0; break; }
                bits |= 1 << k;
            }
            if (!bits) continue;
            faces.push_back(i);
            mask |= bits;
            for (auto v : t.v) corners[v] = corner(uv[v], area);
        }
        if (mask != 15 || faces.empty() || faces.size() % 2) continue;
        // Never move a vertex used by adjacent lights, body or bumper faces.
        for (int i = 0; i < g->numTriangles; ++i) {
            if (std::find(faces.begin(), faces.end(), i) != faces.end()) continue;
            for (auto v : g->triangles[i].v) if (corners[v] >= 0) return atomic;
        }
        auto *texture = source();
        if (!texture) return atomic;
        auto *copy = mat->clone();
        if (!copy) return atomic;
        RpMaterialSetTexture(copy, texture);
        const int index = g->matList.appendMaterial(copy);
        copy->destroy();
        if (index < 0) return atomic;
        g->lock(rw::Geometry::LOCKPOLYGONS | rw::Geometry::LOCKTEXCOORDS);
        for (int i : faces) {
            auto &t = g->triangles[i];
            t.matId = index;
            for (auto v : t.v) {
                uv[v].u = ((corners[v] & 1) ? 31.5f : .5f) / 64;
                uv[v].v = ((corners[v] & 2) ? 31.5f : .5f) / 64;
            }
        }
        // Keep the original triangle winding after splitting the material.
        g->flags &= ~rw::Geometry::TRISTRIP;
        g->unlock();
    }
    return atomic;
}

static void apply(RpClump *clump) { RpClumpForAllAtomics(clump, map, nil); }
}
