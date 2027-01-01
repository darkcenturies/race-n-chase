#include "ModData.h"
#include "CollectionFeatures.h"
#include <algorithm>
#include <filesystem>

namespace {
struct VegetationFilter {
    struct Area { float left, right, bottom, top; };
    std::vector<Area> protectedAreas;
    std::vector<std::string> scenes, omitted;
    std::vector<std::vector<std::string>> plants;
};

const VegetationFilter& VegetationRules()
{
    static const auto rules = [] {
        VegetationFilter result;
        for (const auto& row : ModData::Rows("world")) {
            if (row.size() < 2) continue;
            if (row[0] == "vegetation") result.scenes.push_back(row[1]);
            if (row[0] == "omit") result.omitted.push_back(row[1]);
            if (row[0] == "plant" && row.size() >= 3) result.plants.push_back(row);
            if (row[0] == "preserve") {
                VegetationFilter::Area a{};
                if (row.size()!=5 || !ModData::Number(row[1],a.left) || !ModData::Number(row[2],a.right) ||
                    !ModData::Number(row[3],a.bottom) || !ModData::Number(row[4],a.top) ||
                    a.left > a.right || a.bottom > a.top) return VegetationFilter{};
                result.protectedAreas.push_back(a);
            }
        }
        return result;
    }();
    return rules;
}

bool& BetaVegetation()
{
    static bool enabled = CollectionFeatures::Enabled("GTA_COLLECTION_VEGETATION_ACTIVE");
    return enabled;
}

bool BetaVegetationScene(const char *filename)
{
    if (!BetaVegetation()) return false;
    // LoadLine turns CR/LF into trailing spaces and reuses the buffer for IPL rows.
    auto file = std::filesystem::path(filename).filename().string();
    file.erase(file.find_last_not_of(' ') + 1);
    for (const auto& scene : VegetationRules().scenes)
        if (!_stricmp(file.c_str(), scene.c_str())) return true;
    return false;
}

// Skip whole placements before building or dummy creation, including their collision.
// MatchModelName also resolves LOD names such as LODepatchttwrs against treepatchttwrs.
bool OmitBetaVegetation(const char *line)
{
    char name[24];
    float x, y;
    if (sscanf(line, "%*d %23s %f %f", name, &x, &y) != 3) return false;
    const auto& rules = VegetationRules();
    for (const auto& area : rules.protectedAreas)
        if (x >= area.left && x <= area.right && y >= area.bottom && y <= area.top) return false;
    for (const auto& model : rules.omitted)
        if (!_stricmp(name, model.c_str())) return true;
    return MatchModelName(name, TreeNames) || MatchModelName(name, OptimizedNames);
}

// Some shrubs and roof trees share an atomic with buildings or walkable ground.
// Only collapse their own triangles, before librw builds the D3D9 index buffer.
// Keep strip counts intact and never change shared materials or texture dictionaries.
void FilterBetaPlantMeshes(const char *name, RpAtomic *atomic)
{
    if (!BetaVegetation()) return;
    for (const auto &plant : VegetationRules().plants) {
        if (_stricmp(name, plant[1].c_str())) continue;
        auto *geometry = RpAtomicGetGeometry(atomic);
        if (!geometry || !geometry->meshHeader || geometry->instData) return;
        auto *header = geometry->meshHeader;
        for (unsigned i = 0; i < header->numMeshes; ++i) {
            auto &mesh = header->getMeshes()[i];
            auto *texture = mesh.material ? mesh.material->texture : nullptr;
            if (!texture || !mesh.indices || !mesh.numIndices) continue;
            for (size_t j=2; j<plant.size(); ++j) {
                if (!_stricmp(texture->name, plant[j].c_str())) {
                    std::fill_n(mesh.indices, mesh.numIndices, mesh.indices[0]);
                    break;
                }
            }
        }
        return;
    }
}
}
