#include "ModData.h"
// Included by the GTA III pedestrian model implementation.
#include "CollectionFeatures.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
struct CollectionPedVariant {
    std::string mesh;
    std::string dictionary;
};

struct CollectionPedAssets {
    explicit CollectionPedAssets(const CPedModelInfo& original)
        : clump(original.m_clump), collision(original.m_hitColModel)
#ifdef PED_SKIN
        , head(original.m_head), leftHand(original.m_lhand), rightHand(original.m_rhand)
#endif
    {}
    RpClump* clump;
    CColModel* collision;
#ifdef PED_SKIN
    RpAtomic* head;
    RpAtomic* leftHand;
    RpAtomic* rightHand;
#endif
    RwTexDictionary* textures = nullptr;
};

bool collectionPedAlternate;
std::unordered_map<CPedModelInfo*, std::unique_ptr<CollectionPedAssets>> collectionPedAssets;

const std::unordered_map<int, CollectionPedVariant>& CollectionPedTable()
{
    static const auto variants = [] {
        std::unordered_map<int, CollectionPedVariant> result;
        const wchar_t* root = _wgetenv(L"GTA_COLLECTION_MOD_MENU");
        if (!root || !CollectionFeatures::MountedWorld()) return result;
        const auto dir = std::filesystem::path(root) / "collection-live" / ModData::MenuOwner("world-people");
        std::ifstream input(dir / "peds.txt");
        int id;
        bool shared;
        while (input >> id >> shared) {
            if (id <= 0 || id >= MODELINFOSIZE) continue;
            const auto leaf = std::to_string(id);
            result.emplace(id, CollectionPedVariant{(dir / (leaf + ".dff")).u8string(),
                (dir / (shared ? "shared.txd" : leaf + ".txd")).u8string()});
        }
        return result;
    }();
    return variants;
}

RwFrame* CollectionPedFrameNames(RwFrame* frame, void* context)
{
    auto& names = *static_cast<std::vector<std::string>*>(context);
    names.emplace_back(GetFrameNodeName(frame));
    RwFrameForAllChildren(frame, CollectionPedFrameNames, context);
    return frame;
}

bool CollectionPedSkeletonMatches(RpClump* current, RpClump* replacement)
{
#ifdef PED_SKIN
    const bool skinned = IsClumpSkinned(current);
    if (skinned != (IsClumpSkinned(replacement) != nullptr)) return false;
    if (skinned) {
        const auto* old = GetAnimHierarchyFromClump(current);
        const auto* next = GetAnimHierarchyFromClump(replacement);
        if (!old || !next || old->numNodes != next->numNodes) return false;
        for (int i = 0; i < old->numNodes; ++i)
            if (old->nodeInfo[i].id != next->nodeInfo[i].id ||
                old->nodeInfo[i].flags != next->nodeInfo[i].flags) return false;
        return true;
    }
#endif
    std::vector<std::string> old, next;
    RwFrameForAllChildren(RpClumpGetFrame(current), CollectionPedFrameNames, &old);
    RwFrameForAllChildren(RpClumpGetFrame(replacement), CollectionPedFrameNames, &next);
    return !old.empty() && old == next;
}

bool CollectionRestorePed(CPedModelInfo& model)
{
    auto found = collectionPedAssets.find(&model);
    if (found == collectionPedAssets.end()) return false;
    auto assets = std::move(found->second);
    collectionPedAssets.erase(found);
    model.DeleteRwObject();
    RwTexDictionaryDestroy(assets->textures);
    model.m_clump = assets->clump;
    model.m_hitColModel = assets->collision;
#ifdef PED_SKIN
    model.m_head = assets->head;
    model.m_lhand = assets->leftHand;
    model.m_rhand = assets->rightHand;
#endif
    return true;
}
}

void CollectionPreparePed(CPedModelInfo& model)
{
    if (model.GetNumRefs() || !model.GetRwObject()) return;
    if (!collectionPedAlternate) {
        CollectionRestorePed(model);
        return;
    }
    if (collectionPedAssets.count(&model)) return;
    const auto& variants = CollectionPedTable();
    const auto found = std::find_if(variants.begin(), variants.end(), [&model](const auto& pair) {
        return CModelInfo::GetModelInfo(pair.first) == &model;
    });
    if (found == variants.end()) return;

    const auto& variant = found->second;
    auto* previous = RwTexDictionaryGetCurrent();
    auto* dictionaryStream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, variant.dictionary.c_str());
    if (!dictionaryStream) return;
    auto* textures = RwStreamFindChunk(dictionaryStream, rwID_TEXDICTIONARY, nullptr, nullptr) ?
        RwTexDictionaryGtaStreamRead(dictionaryStream) : nullptr;
    RwStreamClose(dictionaryStream, nullptr);
    if (!textures) return;
    RwTexDictionarySetCurrent(textures);
    auto* stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, variant.mesh.c_str());
    auto* clump = stream && RwStreamFindChunk(stream, rwID_CLUMP, nullptr, nullptr) ?
        RpClumpStreamRead(stream) : nullptr;
    auto* lod = clump && RwStreamFindChunk(stream, rwID_CLUMP, nullptr, nullptr) ?
        RpClumpStreamRead(stream) : nullptr;
    if (stream) RwStreamClose(stream, nullptr);
    RwTexDictionarySetCurrent(previous);
    if (!clump || !CollectionPedSkeletonMatches(model.m_clump, clump)) {
        if (lod) RpClumpDestroy(lod);
        if (clump) RpClumpDestroy(clump);
        RwTexDictionaryDestroy(textures);
        return;
    }

    auto assets = std::make_unique<CollectionPedAssets>(model);
    assets->textures = textures;
    model.m_hitColModel = nullptr;
#ifdef PED_SKIN
    model.m_head = model.m_lhand = model.m_rhand = nullptr;
#endif
    RwTexDictionarySetCurrent(textures);
    model.SetClump(clump);
    if (lod) {
        int nearCount = 0, farCount = 0;
        auto count = [](RpAtomic* atomic, void* value) {
            ++*static_cast<int*>(value);
            return atomic;
        };
        RpClumpForAllAtomics(clump, count, &nearCount);
        RpClumpForAllAtomics(lod, count, &farCount);
        if (nearCount <= 16 && farCount <= 16) model.SetLowDetailClump(lod);
        RpClumpDestroy(lod);
    }
    RwTexDictionarySetCurrent(previous);
    collectionPedAssets.emplace(&model, std::move(assets));
}

bool CollectionSetPedestrianModels(bool enabled)
{
    if (CollectionPedTable().empty()) return false;
    collectionPedAlternate = enabled != CollectionFeatures::Component(ModData::MenuOwner("world-people").c_str(), false);
    return true;
}
