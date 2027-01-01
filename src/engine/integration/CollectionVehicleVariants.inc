#include "ModData.h"
// Included by VehicleModelInfo.cpp in the GTA III host.
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <vector>
#include "CollectionFeatures.h"
#include "FileLoader.h"

namespace {
struct CollectionVehicleVariant {
    std::string label;
    int wheel = -1;
    float scale = 1.0f;
    unsigned components = 0;
    bool genericTxd = false;
    std::filesystem::path stem;
};
struct CollectionVehicleAssets {
    explicit CollectionVehicleAssets(CVehicleModelInfo& original) : base(original) {}
    CVehicleModelInfo base;
    RwTexDictionary* textures = nullptr;
    std::unique_ptr<CColModel> collision;
};
bool collectionVehicleAlternate = false;
std::map<CVehicleModelInfo*, std::unique_ptr<CollectionVehicleAssets>> collectionVehicleAssets;

const std::map<int, CollectionVehicleVariant>& CollectionVehicleTable()
{
    static const auto variants = [] {
        std::map<int, CollectionVehicleVariant> result;
        const wchar_t* root = _wgetenv(L"GTA_COLLECTION_MOD_MENU");
        if (!root || !CollectionFeatures::MountedWorld()) return result;
        const auto directory = std::filesystem::path(root) / "collection-live" / ModData::MenuOwner("world-vehicles");
        std::ifstream input(directory / "vehicles.txt");
        std::string text;
        while (std::getline(input, text)) {
            std::istringstream row(text);
            int id;
            CollectionVehicleVariant variant;
            if (!(row >> id >> variant.label >> variant.wheel >> variant.scale >> std::hex >> variant.components >> variant.genericTxd))
                continue;
            variant.stem = directory / std::to_string(id);
            result.emplace(id, std::move(variant));
        }
        return result;
    }();
    return variants;
}

bool CollectionRestoreVehicle(CVehicleModelInfo& model)
{
    auto found = collectionVehicleAssets.find(&model);
    if (found == collectionVehicleAssets.end()) return false;
    auto assets = std::move(found->second);
    collectionVehicleAssets.erase(found);
    model.DeleteRwObject();
    RwTexDictionaryDestroy(assets->textures);
    // Handling and paint can also change live while this model is active.
    assets->base.m_numColours = model.m_numColours;
    std::copy(std::begin(model.m_colours1), std::end(model.m_colours1), assets->base.m_colours1);
    std::copy(std::begin(model.m_colours2), std::end(model.m_colours2), assets->base.m_colours2);
    assets->base.m_currentColour1 = assets->base.m_currentColour2 = 255;
    model = assets->base;
    return true;
}

void CollectionPrepareVehicle(CVehicleModelInfo& model)
{
    if (model.GetNumRefs() || !model.GetRwObject()) return;
    if (!collectionVehicleAlternate) {
        CollectionRestoreVehicle(model);
        return;
    }
    if (collectionVehicleAssets.count(&model)) return;
    const auto& variants = CollectionVehicleTable();
    auto found = std::find_if(variants.begin(), variants.end(), [&model](const auto& pair) {
        return CModelInfo::GetModelInfo(pair.first) == &model;
    });
    if (found == variants.end()) return;
    const auto& variant = found->second;
    const auto txd = variant.genericTxd ? (variant.stem.parent_path() / "shared.txd").u8string() : variant.stem.u8string() + ".txd";
    auto* textures = CFileLoader::LoadTexDictionary(txd.c_str());
    if (!textures) return;
    auto* previous = RwTexDictionaryGetCurrent();
    RwTexDictionarySetCurrent(textures);
    auto* stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, (variant.stem.u8string() + ".dff").c_str());
    auto* clump = stream && RwStreamFindChunk(stream, rwID_CLUMP, nullptr, nullptr) ?
        RpClumpStreamRead(stream) : nullptr;
    if (stream) RwStreamClose(stream, nullptr);
    RwTexDictionarySetCurrent(previous);
    if (!clump) {
        RwTexDictionaryDestroy(textures);
        return;
    }

    auto assets = std::make_unique<CollectionVehicleAssets>(model);
    assets->textures = textures;
    std::ifstream col(variant.stem.u8string() + ".col", std::ios::binary);
    if (col) {
        std::vector<uint8> payload(std::istreambuf_iterator<char>(col), {});
        if (!payload.empty()) {
            assets->collision = std::make_unique<CColModel>();
            CFileLoader::LoadCollisionModel(payload.data(), *assets->collision, model.GetModelName());
            model.SetColModel(assets->collision.get());
        }
    }
    std::strncpy(model.m_gameName, variant.label.c_str(), sizeof(model.m_gameName) - 1);
    std::replace(model.m_gameName, model.m_gameName + std::strlen(model.m_gameName), '_', ' ');
    if (model.m_vehicleType == VEHICLE_TYPE_CAR) {
        auto* wheel = variant.wheel < 0 ? nullptr : CModelInfo::GetModelInfo(variant.wheel);
        if (variant.wheel < 0 || (wheel && wheel->IsSimple())) model.m_wheelId = variant.wheel;
        model.m_wheelScale = variant.scale;
    }
    model.m_compRules = variant.components;
    model.m_numComps = 0;
    model.m_currentColour1 = model.m_currentColour2 = 255;
    RwTexDictionarySetCurrent(textures);
    model.SetClump(clump);
    RwTexDictionarySetCurrent(previous);
    collectionVehicleAssets.emplace(&model, std::move(assets));
}
}

bool CollectionSetVehicleModels(bool enabled)
{
    if (CollectionVehicleTable().empty()) return false;
    collectionVehicleAlternate = enabled != CollectionFeatures::Component(ModData::MenuOwner("world-vehicles").c_str(), false);
    return true;
}
