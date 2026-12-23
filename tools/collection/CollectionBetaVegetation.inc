#include "CollectionFeatures.h"
#include <algorithm>
#include <filesystem>

namespace {
bool BetaVegetation()
{
    static const bool enabled = CollectionFeatures::Enabled("GTA_COLLECTION_BETA_VEGETATION");
    return enabled;
}

bool BetaVegetationScene(const char *filename)
{
    if (!BetaVegetation()) return false;
    // LoadLine turns CR/LF into trailing spaces and reuses the buffer for IPL rows.
    auto file = std::filesystem::path(filename).filename().string();
    file.erase(file.find_last_not_of(' ') + 1);
    for (auto scene : {"industne.ipl", "industnw.ipl", "industse.ipl", "industsw.ipl",
                       "comntop.ipl", "comnbtm.ipl", "comse.ipl", "comsw.ipl"})
        if (!_stricmp(file.c_str(), scene)) return true;
    return false;
}

// Skip whole placements before building or dummy creation, including their collision.
// MatchModelName also resolves LOD names such as LODepatchttwrs against treepatchttwrs.
bool OmitBetaVegetation(const char *line)
{
    char name[24];
    float x, y;
    if (sscanf(line, "%*d %23s %f %f", name, &x, &y) != 3) return false;
    // Casino grounds span y=-1521..-1268. Include the curb at x=395, exclude the
    // hedge across the street at x=390. The roof garden is part of the casino.
    if (x >= 394 && x <= 555 && y >= -1522 && y <= -1267) return false;
    // In the pinned III loader OptimizedNames adds the dedicated tree shadows.
    // The two track pieces contain only tree shadows, and ind_land006 is a shrub.
    return MatchModelName(name, TreeNames) || MatchModelName(name, OptimizedNames) ||
           !_stricmp(name, "trackshad04b") || !_stricmp(name, "trackshad06b") ||
           !_stricmp(name, "ind_land006");
}

// Some shrubs and roof trees share an atomic with buildings or walkable ground.
// Only collapse their own triangles, before librw builds the D3D9 index buffer.
// Keep strip counts intact and never change shared materials or texture dictionaries.
void FilterBetaPlantMeshes(const char *name, RpAtomic *atomic)
{
    if (!BetaVegetation()) return;
    static const struct { const char *model; const char *textures[9]; } plants[] = {
        {"ind_land105", {"shrub_64hva"}},
        {"ind_land122", {"shrub_64hva"}},
        {"ind_land143", {"shrub_64hva"}},
        {"ind_newrizzos", {"shrub_64hva", "pinelo128", "ivy3new", "ivy4new"}},
        {"amcounder", {"tree2_128"}},
        {"block4_ground01", {"shrubg"}},
        {"condo_ivy", {"ivy4"}},
        {"tshrorckgrdn", {"tree_shadow_texture"}},
        {"tshrorckgrdn_alfas", {"jap_bush_texture", "jap_bush2_texture", "bark",
                              "waterlili01_64", "waterlili02_64", "waterlili03_64", "wtrlilidetail01_64"}}
    };
    for (const auto &plant : plants) {
        if (_stricmp(name, plant.model)) continue;
        auto *geometry = RpAtomicGetGeometry(atomic);
        if (!geometry || !geometry->meshHeader || geometry->instData) return;
        auto *header = geometry->meshHeader;
        for (unsigned i = 0; i < header->numMeshes; ++i) {
            auto &mesh = header->getMeshes()[i];
            auto *texture = mesh.material ? mesh.material->texture : nullptr;
            if (!texture || !mesh.indices || !mesh.numIndices) continue;
            for (auto part : plant.textures) {
                if (!part) break;
                if (!_stricmp(texture->name, part)) {
                    std::fill_n(mesh.indices, mesh.numIndices, mesh.indices[0]);
                    break;
                }
            }
        }
        return;
    }
}
}
