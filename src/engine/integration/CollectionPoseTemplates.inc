#include "ModData.h"
#include "CollectionFeatures.h"
#include "AnimationLayers.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>

namespace {
struct CollectionPose {
    std::unique_ptr<CAnimBlendAssociation> alternative;
    bool weapon;
};
std::map<CAnimBlendAssociation*,CollectionPose> collectionPoseTemplates;
std::map<CAnimBlendAssociation*, std::unique_ptr<CAnimBlendAssociation>> collectionMovementTemplates;

bool PoseProviderActive()
{
    const auto& owner=WeaponBindings::Get().poseOwner;
    return !owner.empty() && CollectionFeatures::Component(owner.c_str(),false);
}

bool IsMovementClip(const std::string& name)
{
    for (const auto& row:ModData::Rows("outfits")) {
        if (row.size()!=3 || row[0]!="movement" || row[2].empty()) continue;
        if ((row[1]=="prefix" && name.rfind(row[2],0)==0) || (row[1]=="clip" && name==row[2])) return true;
    }
    return false;
}

void PrepareCollectionMovementBank(gta2k_animation::Bytes& base, std::size_t capacity)
{
    using namespace gta2k_animation;
    if (base.empty() || !PoseProviderActive()) return;
    const wchar_t* root = _wgetenv(L"GTA_COLLECTION_MOD_MENU");
    if (!root || !*root) return;
    const auto& provider=ModData::MenuOwner("world-behaviour");
    if (provider.empty()) return;
    const char* donor = CollectionFeatures::Component(provider.c_str(), false) ? "off-ped.ifp" : "on-ped.ifp";
    std::ifstream input(std::filesystem::path(root) / "collection-live" / provider / donor,
                        std::ios::binary | std::ios::ate);
    const auto length = input.tellg();
    if (length <= 0 || length > std::streamoff(MaxBytes)) return;
    Bytes bytes(static_cast<std::size_t>(length));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) return;
    try {
        const auto stock = Parse(base);
        const auto alternate = Parse(bytes, true);
        if (stock.block != alternate.block || stock.clips.size() >= capacity) return;
        auto count = static_cast<std::uint32_t>(stock.clips.size());
        for (const auto& clip : stock.clips) {
            if (!IsMovementClip(clip.name) || clip.name.size() > 19 || count >= capacity) continue;
            const auto other = std::find_if(alternate.clips.begin(), alternate.clips.end(),
                [&](const Clip& entry) { return entry.name == clip.name; });
            if (other == alternate.clips.end() || other->tracks.size() != clip.tracks.size()) continue;
            const bool compatible = std::all_of(clip.tracks.begin(), clip.tracks.end(), [&](const auto& track) {
                auto match = other->tracks.find(track.first);
                return match != other->tracks.end() && match->second.format == track.second.format;
            });
            if (!compatible) continue;
            const auto name = "mb_" + clip.name;
            if (std::any_of(stock.clips.begin(), stock.clips.end(),
                [&](const Clip& entry) { return entry.name == name; })) continue;
            const auto size = name.size() + 1;
            const auto padded = (size + 3) & ~std::size_t(3);
            const auto start = base.size();
            if (start + 8 + padded + other->motion.end - other->motion.start > MaxBytes) break;
            base.resize(start + 8 + padded);
            std::memcpy(base.data() + start, "NAME", 4);
            Put32(base, start + 4, std::uint32_t(size));
            std::memcpy(base.data() + start + 8, name.c_str(), size);
            base.insert(base.end(), bytes.begin() + other->motion.start, bytes.begin() + other->motion.end);
            ++count;
        }
        Put32(base, 4, std::uint32_t(base.size() - 8));
        Put32(base, stock.info.body, count);
    } catch (const std::runtime_error&) {
        // Imported banks with a different layout retain the original templates.
    }
}


void PrepareCollectionPoseTemplates(CAnimBlendAssocGroup* group,RpClump* clump,const char* blockName)
{
    if (!PoseProviderActive()) return;
    auto* block=CAnimManager::GetAnimationBlock(blockName);
    if (!block) return;
    for(int i=0;i<group->numAssociations;++i){
        auto* original=&group->assocList[i];
        const char* name=original->hierarchy->name;
        if (auto* movement = CAnimManager::GetAnimation((std::string("mb_") + name).c_str(), block)) {
            auto pose = std::make_unique<CAnimBlendAssociation>();
            pose->Init(clump, movement);
            pose->animId = original->animId;
            pose->flags = original->flags;
            collectionMovementTemplates.emplace(original, std::move(pose));
        }
        auto* alternate=CAnimManager::GetAnimation((std::string("sw_")+name).c_str(),block);
        if (!alternate) continue;
        auto pose=std::make_unique<CAnimBlendAssociation>();
        pose->Init(clump,alternate);
        pose->animId=original->animId;
        pose->flags=original->flags;
        bool weapon=false;
        for (const auto& clip:WeaponBindings::Get().clips)
            if (!_stricmp(name,clip.target)) { weapon=true; break; }
        collectionPoseTemplates.emplace(original,CollectionPose{std::move(pose),weapon});
    }
}
}

CAnimBlendAssociation* CollectionPoseTemplate(CAnimBlendAssociation* original)
{
    const auto iter=collectionPoseTemplates.find(original);
    if (iter != collectionPoseTemplates.end()) {
        const bool alternate = iter->second.weapon ? !CollectionFeatures::WeaponEffects() : CollectionFeatures::ReclinedPoses();
        if (alternate) return iter->second.alternative.get();
    }
    const auto& provider=ModData::MenuOwner("world-behaviour");
    if (!provider.empty() && CollectionFeatures::WorldPedBehaviour() != CollectionFeatures::Component(provider.c_str(), false)) {
        auto movement = collectionMovementTemplates.find(original);
        if (movement != collectionMovementTemplates.end()) return movement->second.get();
    }
    return original;
}
