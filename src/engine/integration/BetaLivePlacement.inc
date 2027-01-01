#include <set>
// Included from FileLoader.cpp after the ordinary IPL and vegetation helpers.
// The caller pauses world processing, drains streaming, evicts static RW objects,
// runs Begin, refreshes the collision dictionaries, then runs Finish.
#include <array>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>
#include <unordered_map>
#include <vector>
#include "Pools.h"

namespace BetaMap {
using Key = std::array<float, 11>; // ID, translation, scale and orientation, including duplicate instances
struct Record {
    Key key;
    bool parked = false;
    bool visible = false;
    bool solid = false;
    bool big = false;
};
struct Definition {
    std::string line, name, txd;
    int count = 0, flags = 0, on = 0, off = 0;
    float distances[3] = {};
    bool timed = false;
};
struct Map {
    std::map<int, Definition> models;
    std::map<Key, std::vector<std::string>> instances;
    std::map<int, std::vector<std::string>> effects;
    std::unordered_set<int> resized;
};
static Map current;
static std::unordered_map<CEntity*, Record> entities;
static std::vector<CEntity*> reattach;
static std::vector<std::string> create;
static bool pending = false;

static bool keyFrom(const char* line, Key& k)
{
    char name[24];
    int id;
    if (sscanf(line, "%d %23s %f %f %f %f %f %f %f %f %f %f",
               &id, name, &k[1], &k[2], &k[3], &k[4], &k[5],
               &k[6], &k[7], &k[8], &k[9], &k[10]) != 12 ||
        id < 0 || id >= MODELINFOSIZE) return false;
    k[0] = float(id);
    for (float value : k) if (!std::isfinite(value)) return false;
    return true;
}

static void remember(CEntity* entity, const char* line)
{
    if (!CollectionFeatures::Enabled("GTA_COLLECTION_COMPONENTS")) return;
    Key key;
    if (keyFrom(line, key)) entities[entity] = Record{key};
}

void forget(CEntity* entity)
{
    if (!entities.empty()) entities.erase(entity);
}

void transfer(CEntity* from, CEntity* to)
{
    auto found = entities.find(from);
    if (found == entities.end()) return;
    Record copy = found->second;
    entities.erase(found);
    entities[to] = copy;
}

static std::string clean(std::string row)
{
    const auto comment = row.find('#');
    if (comment != std::string::npos) row.resize(comment);
    for (char& ch : row) if (ch == ',' || ch < ' ') ch = ' ';
    row.erase(row.find_last_not_of(' ') + 1);
    row.erase(0, row.find_first_not_of(' '));
    return row;
}

static bool load(const std::filesystem::path& base, Map& result)
{
    std::ifstream dat(base / "data/gta3.dat");
    if (!dat) return false;
    // Resolve overlays in DAT order, just as the collision reader does.
    std::map<int, std::array<float, 6>> boxes;
    size_t effectCount = 0;
    std::string entry;
    while (std::getline(dat, entry)) {
        entry = clean(entry);
        if (entry == "EXIT") break;
        if (entry.compare(0, 8, "COLFILE ") == 0) {
            std::string tag, path;
            int level;
            std::istringstream col(entry);
            if (!(col >> tag >> level >> path)) return false;
            std::replace(path.begin(), path.end(), '\\', '/');
            if (_strnicmp(path.c_str(), "data/maps/", 10)) continue;
            std::ifstream input(base / path, std::ios::binary);
            if (!input) return false;
            std::vector<uint8_t> bytes;
            for (;;) {
                auto status = re3col::Next([&](uint8_t* buf, uint32_t count) {
                    input.read((char*)buf, count);
                    return int(input.gcount());
                }, bytes);
                if (status == re3col::Result::End) break;
                if (status != re3col::Result::Record || bytes.size() < 64) return false;
                bytes[23] = 0;
                int id = -1;
                auto* info = CModelInfo::GetModelInfo((char*)bytes.data(), &id);
                if (info && info->IsSimple()) memcpy(boxes[id].data(), bytes.data() + 40, 24);
            }
            continue;
        }
        bool ide = entry.compare(0, 4, "IDE ") == 0;
        if (!ide && entry.compare(0, 4, "IPL ") != 0) continue;
        const auto relative = clean(entry.substr(4));
        auto file = base / relative;
        if (!ide && _wcsicmp(file.extension().c_str(), L".ipl")) continue;
        const bool vegetation = !ide && BetaVegetationScene(relative.c_str());
        std::ifstream stream(file);
        if (!stream) return false;
        std::string section, line;
        while (std::getline(stream, line)) {
            line = clean(line);
            if (line.empty()) continue;
            if (section.empty()) { section = line; continue; }
            if (line == "end") { section.clear(); continue; }
            if (!ide && section == "inst") {
                if (vegetation && OmitBetaVegetation(line.c_str())) continue;
                Key key;
                if (!keyFrom(line.c_str(), key)) return false;
                result.instances[key].push_back(line);
            } else if (ide && section == "2dfx") {
                // The native light reader expects two quoted texture names and
                // CBaseModelInfo holds a byte-sized count of contiguous effects.
                int id, type;
                if (sscanf(line.c_str(), "%d %*f %*f %*f %*d %*d %*d %*d %d", &id, &type) != 2 ||
                    id < 0 || id >= MODELINFOSIZE || ++effectCount > TWODFXSIZE ||
                    result.effects[id].size() >= 255) return false;
                if (type == EFFECT_LIGHT) {
                    size_t pos = 0;
                    for (int i = 0; i < 2; ++i) {
                        auto begin = line.find('"', pos);
                        if (begin == std::string::npos) return false;
                        auto end = line.find('"', begin + 1);
                        if (end == std::string::npos || end - begin > 32) return false;
                        pos = end + 1;
                    }
                }
                result.effects[id].push_back(line);
            } else if (ide && (section == "objs" || section == "tobj")) {
                std::istringstream parser(line);
                Definition def;
                int id;
                if (!(parser >> id >> def.name >> def.txd >> def.count) ||
                    id < 0 || id >= MODELINFOSIZE || def.count < 1 || def.count > 3 ||
                    def.name.size() >= 24 || def.txd.size() >= 20) return false;
                for (int j = 0; j < def.count; ++j)
                    if (!(parser >> def.distances[j]) || !std::isfinite(def.distances[j])) return false;
                if (!(parser >> def.flags)) return false;
                def.timed = section == "tobj";
                if (def.timed && !(parser >> def.on >> def.off)) return false;
                def.line = line;
                result.models[id] = def;
            }
        }
        if (stream.bad()) return false;
    }
    if (dat.bad() || result.models.empty() || result.instances.empty()) return false;
    for (const auto& pair : boxes) {
        auto* col = CModelInfo::GetColModel(pair.first);
        const auto& expected = pair.second;
        if (!col || memcmp(expected.data(), &col->boundingBox.min.x, 12) ||
                    memcmp(expected.data()+3, &col->boundingBox.max.x, 12))
            result.resized.insert(pair.first);
    }
    for (const auto& pair : result.instances)
        if (!result.models.count(int(pair.first[0]))) return false;
    for (const auto& pair : result.effects)
        if (!result.models.count(pair.first)) return false;
    return true;
}

static bool changed(int id, const Definition& def)
{
    auto old = current.models.find(id);
    return old == current.models.end() || old->second.line != def.line;
}

static void updateDefinition(int id, Definition& def)
{
    // Never allocate a second info object when a previously removed pack returns.
    auto* model = static_cast<CSimpleModelInfo*>(CModelInfo::GetModelInfo(id));
    if (!model) {
        if (def.timed) CFileLoader::LoadTimeObject(def.line.c_str());
        else CFileLoader::LoadObject(def.line.c_str());
        return;
    }
    model->SetNumAtomics(def.count);
    model->SetLodDistances(def.distances);
    model->m_firstDamaged = def.count < 2 ? 0 : def.distances[0] >= def.distances[1] ? 1 :
        def.count == 3 && def.distances[1] >= def.distances[2] ? 2 : 0;
    SetModelInfoFlags(model, def.flags);
    if (def.timed) static_cast<CTimeModelInfo*>(model)->SetTimes(def.on, def.off);
    model->SetTexDictionary(def.txd.c_str());
    if (model->m_isBigBuilding) {
        model->SetRelatedModel(nil);
        model->m_isBigBuilding = false;
    }
}

static void park(CEntity* entity, Record& record)
{
    CWorld::Remove(entity);
    CWorld::RemoveReferencesToDeletedObject(entity);
    if (!entity->IsBuilding()) {
        // A streamed dummy may currently be a physical CObject.
        delete entity;
        return;
    }
    // Zone lists refer to building pool indices, and the running route graph
    // holds CTreadable pointers. Keep both valid until CWorld shuts down.
    entity->DeleteRwObject();
    record.parked = true;
    record.visible = entity->bIsVisible;
    record.solid = entity->bUsesCollision;
    record.big = entity->bIsBIGBuilding;
    entity->bIsVisible = entity->bUsesCollision = entity->bIsBIGBuilding = false;
}
} // namespace BetaMap

static int changedPlacements;
int BetaMapEdits(){return changedPlacements;}
void BetaStaticSlots(std::set<int>& slots)
{
    for (const auto& pair : BetaMap::entities)
        if(pair.first->IsBuilding() || pair.first->IsDummy())
            slots.insert(pair.first->GetModelIndex());
}
bool BetaLivePlacement(const char* root)
{
    using namespace BetaMap;
    if (!root || !*root || pending || entities.empty()) return false;
    if (current.models.empty()) {
        Map initial;
        const auto classic = std::filesystem::current_path() / "collection-live/classic-base";
        if (!load(std::filesystem::is_directory(classic) ? classic : std::filesystem::current_path(), initial)) {
            const char* base = std::getenv("GTA_COLLECTION_MOD_MENU");
            initial = Map{};
            if (!base || !load(std::filesystem::u8path(base), initial)) return false;
        }
        current = std::move(initial);
    }
    const bool oldVegetation = BetaVegetation();
    BetaVegetation() = CollectionFeatures::Component(ModData::ResourceBinding("vegetation").c_str(), false);
    Map next;
    if (!load(std::filesystem::u8path(root), next)) {
        BetaVegetation() = oldVegetation;
        return false;
    }
    for (const auto& pair : next.models) {
        auto* info = CModelInfo::GetModelInfo(pair.first);
        const auto& def = pair.second;
        if (!info || !changed(pair.first, def)) continue;
        if (!info->IsSimple() || (info->GetModelType() == MITYPE_TIME) != def.timed ||
            _stricmp(info->GetModelName(), def.name.c_str())) {
            BetaVegetation() = oldVegetation;
            return false;
        }
    }

    // Subtract multiplicities rather than respawning every map object. A prop
    // already destroyed by gameplay stays destroyed across an unrelated toggle.
    std::map<Key, int> delta;
    for (const auto& pair : next.instances) delta[pair.first] += int(pair.second.size());
    for (const auto& pair : current.instances) delta[pair.first] -= int(pair.second.size());
    std::vector<CEntity*> retiring, returning;
    for (const auto& pair : entities) {
        int& change = delta[pair.second.key];
        if (pair.second.parked && change > 0) {
            --change;
            returning.push_back(pair.first);
        } else if (!pair.second.parked && change < 0) {
            ++change;
            retiring.push_back(pair.first);
        }
    }
    int buildings = 0, dummies = 0;
    for (const auto& pair : delta) if (pair.second > 0) {
        auto* info = CModelInfo::GetModelInfo(int(pair.first[0]));
        if (info && info->GetObjectID() != -1) dummies += pair.second;
        else buildings += pair.second;
    }
    if (buildings > CPools::GetBuildingPool()->GetNoOfFreeSpaces() ||
        dummies > CPools::GetDummyPool()->GetNoOfFreeSpaces()) {
        BetaVegetation() = oldVegetation;
        return false;
    }

    for (auto* item : retiring) park(item, entities.at(item));
    // Sector membership is derived from the collision bounding box. Unlink with
    // the OLD bounds, then relink these same objects after the COL pass.
    for (auto& pair : entities) {
        CEntity* item = pair.first;
        if (pair.second.parked || (!item->IsBuilding() && !item->IsDummy())) continue;
        const int id = item->GetModelIndex();
        const auto def = next.models.find(id);
        if (!next.resized.count(id) && (def == next.models.end() || !changed(id, def->second))) continue;
        CWorld::Remove(item);
        reattach.push_back(item);
    }
    for (auto* item : returning) {
        Record& record = entities.at(item);
        record.parked = false;
        item->bIsVisible = record.visible;
        item->bUsesCollision = record.solid;
        item->bIsBIGBuilding = record.big;
        reattach.push_back(item);
    }
    for (auto& pair : next.models)
        if (changed(pair.first, pair.second)) updateDefinition(pair.first, pair.second);
    if (next.effects != current.effects) {
        // The linked pair declares its fixtures in GTA3.DAT's IDEs. Rebuild the
        // whole contiguous table, including removals such as the casino garden.
        // ReInit2dEffects clears the store without releasing the texture refs.
        auto& store = CModelInfo::Get2dEffectStore();
        for (int i = 0; i < store.allocPtr; ++i) store.store[i].Shutdown();
        CModelInfo::ReInit2dEffects();
        for (const auto& pair : next.effects)
            for (const auto& line : pair.second) CFileLoader::Load2dEffect(line.c_str());
    }
    for (const auto& pair : next.models) {
        auto* model = static_cast<CSimpleModelInfo*>(CModelInfo::GetModelInfo(pair.first));
        if (changed(pair.first, pair.second)) model->SetupBigBuilding();
        if (model->m_isBigBuilding && model->GetRelatedModel()) {
            auto* related = model->GetRelatedModel();
            int index = related->m_firstDamaged ? related->m_firstDamaged : related->m_numAtomics;
            if (index > 0) model->m_lodDistances[2] = related->m_lodDistances[index - 1];
        }
    }
    for (const auto& pair : delta)
        for (int j = 0; j < pair.second; ++j) create.push_back(next.instances.at(pair.first)[j]);
    changedPlacements=int(retiring.size()+returning.size()+create.size());
    current = std::move(next);
    pending = true;
    printf("Beta map: %zu out, %zu returning, %zu new, vegetation filter %d\n",
           retiring.size(), returning.size(), create.size(), int(BetaVegetation()));
    return true;
}

void BetaLivePlacementFinish()
{
    using namespace BetaMap;
    if (!pending) return;
    for (auto* entity : reattach) {
        if (entity->IsBuilding()) {
            auto* model = static_cast<CSimpleModelInfo*>(CModelInfo::GetModelInfo(entity->GetModelIndex()));
            // 1080 changes between a short-range and a large-distance object.
            if (model->m_isBigBuilding && !entity->bIsBIGBuilding) entity->SetupBigBuilding();
            else if (!model->m_isBigBuilding && entity->bIsBIGBuilding) {
                entity->bIsBIGBuilding = entity->bStreamingDontDelete = false;
                entity->bUsesCollision = true;
                entity->m_level = CTheZones::GetLevelFromPosition(&entity->GetPosition());
            }
        }
        CWorld::Add(entity);
    }
    reattach.clear();
    // PathFind's construction arrays were freed at startup. Supplemental
    // physical road pieces must not register into the active traffic graph.
    const bool previous = respawningPortlandProps;
    respawningPortlandProps = true;
    for (const auto& row : create) CFileLoader::LoadObjectInstance(row.c_str());
    respawningPortlandProps = previous;
    // Model ranges and island-list membership may both have changed.
    extern void SceneryReset();
    SceneryReset();
    create.clear();
    pending = false;
}

void BetaLivePlacementShutdown()
{
    using namespace BetaMap;
    extern void BetaLiveStreamsShutdown();
    BetaLiveStreamsShutdown();
    std::vector<CEntity*> removed;
    for (const auto& pair : entities) if (pair.second.parked) removed.push_back(pair.first);
    for (auto* entity : removed) delete entity;
    entities.clear();
    current = Map{};
    reattach.clear();
    create.clear();
    pending = false;
}
