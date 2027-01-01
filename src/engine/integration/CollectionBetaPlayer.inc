// The renderer owns the rig and validates the loaded clump. Stems, variants
// and sibling conventions belong to the selected appearance catalog.
namespace {
using OutfitRow = std::vector<std::string>;
static bool SafeOutfitStem(const std::string& value)
{
    return !value.empty() && value.size()<=48 &&
        value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==std::string::npos;
}
static const OutfitRow* OutfitBody(const char* model)
{
    for (const auto& r : ModData::Rows("outfits"))
        if (r.size()==5 && r[0]=="body" && SafeOutfitStem(r[1]) && r[1].size()<=27 &&
            SafeOutfitStem(r[2]) && SafeOutfitStem(r[3]) &&
            (model ? gta2k_skin::SameName(model,r[1].c_str()) : r[4]=="primary")) return &r;
    return nullptr;
}

static RpClump* BetaClaudeBody(const OutfitRow& body, bool preview)
{
    for (const auto& r : ModData::Rows("outfits")) {
        if (r.size()!=6 || r[0]!="player" || !SafeOutfitStem(r[3]) ||
            !SafeOutfitStem(r[4]) || !SafeOutfitStem(r[5])) continue;
        const auto folder = "collection-live/" + r[3] + "/";
        auto load = [&](const std::string& base, bool rigid) -> RpClump* {
            Re3AppearancePlan actor{};
            actor.size=sizeof(actor);
            actor.flags=rigid ? RE3_APPEARANCE_VALIDATE_TEXTURES : 0;
            actor.model.kind=actor.model_textures.kind=RE3_APPEARANCE_FILE;
            actor.model.rigid=rigid;
            if(base.size()+4 >= sizeof(actor.model.path))return nil;
            strcpy(actor.model.path,(base+".dff").c_str());
            strcpy(actor.model_textures.path,(base+".txd").c_str());
            return CreatePlan(actor,preview);
        };
        if (auto* chosen=load(folder+r[5]+"/"+body[2],true))return chosen;
        // Older staged profiles contain only the original pair.
        if (body[4]=="primary") return load(folder+r[4],false);
    }
    return nil;
}
}

RpClump* CollectionBetaPlayerClump(bool preview)
{
    const auto* body=OutfitBody(nullptr);
    return body ? BetaClaudeBody(*body,preview) : nil;
}

static RpClump* StoryActor(const char* skin, const char* model) try
{
    if (!skin || !model) return nil;
    const auto* body = OutfitBody(CollectionFeatures::PlayerOutfit(model));
    if (!body) return nil;
    if ((*body)[4]=="primary") return Re3AppearanceCreate(skin, false);
    const bool prison = (*body)[4]=="head-only";
    if (!prison && (*body)[4]!="keep-hand") return nil;
    if (CollectionFeatures::BetaPlayer() && !strcmp(skin, DEFAULT_SKIN_NAME))
        if (auto* chosen = BetaClaudeBody(*body, false)) return chosen;

    Re3AppearancePlan outfit{};
    outfit.size = sizeof(outfit);
    outfit.flags = RE3_APPEARANCE_VALIDATE_TEXTURES;
    Re3AppearancePlan jacket{};
    if (Plan(skin, false, jacket) && jacket.model.kind == RE3_APPEARANCE_FILE) {
        auto path = std::filesystem::path(jacket.model.path);
        path.replace_extension();
        std::string suffix = (*body)[3];
        bool rigid = true;
        for (const auto& r : ModData::Rows("outfits"))
            if (r.size()==5 && r[0]=="suffix" && gta2k_skin::SameName(skin,r[1].c_str()) &&
                (*body)[1]==r[2] && SafeOutfitStem(r[3])) {
                suffix=r[3];
                rigid=r[4]!="skinned";
                break;
            }
        const auto stem = path.string() + suffix;
        if (stem.size() + 4 < sizeof(outfit.model.path)) {
            outfit.model.kind = outfit.model_textures.kind = RE3_APPEARANCE_FILE;
            outfit.model.rigid = rigid;
            strcpy(outfit.model.path, (stem + ".dff").c_str());
            strcpy(outfit.model_textures.path, (stem + ".txd").c_str());
            if (Present(nullptr, &outfit.model) && Present(nullptr, &outfit.model_textures))
                if (auto* paired = CreatePlan(outfit, false)) return paired;
        }
    }

    outfit.model.kind = outfit.model_textures.kind = RE3_APPEARANCE_ARCHIVE;
    outfit.model.rigid = 1;
    strcpy(outfit.model.path, "models/gta3");
    strcpy(outfit.model_textures.path, "models/gta3");
    strcpy(outfit.model.entry, ((*body)[1]+".dff").c_str());
    strcpy(outfit.model_textures.entry, ((*body)[1]+".txd").c_str());
    using Owned = std::unique_ptr<RpClump, void(*)(RpClump*)>;
    Owned actor(CreatePlan(outfit, false), Re3AppearanceDestroy);
    if (!actor) return nil;
    if (!CollectionFeatures::BetaPlayer() && !strcmp(skin, DEFAULT_SKIN_NAME)) return actor.release();
    Owned selected(Re3AppearanceCreate(skin, false), Re3AppearanceDestroy);
    // A skinned mesh has no detachable Shead. Keep the chosen actor
    // intact if its pack has no dedicated uniform, e.g. Catalina (1992).
    if (selected && IsClumpSkinned(selected.get())) return selected.release();
    Body target, source;
    if (!CollectBody(actor.get(), target) || !CollectBody(selected.get(), source)) return actor.release();
    // CollectBody indexes by semantic frame, independent of DFF serialization.
    // SetGeometry retains the donor's geometry, materials and textures.
    for (int i = 1; i < 17; ++i) {
        const auto name = gta2k_skin::PlayerFrames[i];
        if (prison ? !gta2k_skin::SameName(name, "Shead") : gta2k_skin::SameName(name, "SRhand")) continue;
        RpAtomicSetGeometry(target.atomics[i], RpAtomicGetGeometry(source.atomics[i]), 0);
    }
    return actor.release();
} catch (...) { return nil; }

#if defined(INTEGRATED_BETA) && defined(RNC_QA)
#include "PlayerPed.h"
#include <fstream>
extern bool CollectionVerifying();

// Inspect the rendered clump itself. Looking up the file or skin key alone
// would miss a rejected replacement or a stale texture dictionary.
static bool BetaClaudeReadback(std::ostream& log, const char* label, RpClump* clump,
                               int expectedVertices, unsigned expectedTextures, bool mixed = false)
{
    Body body;
    if (!CollectBody(clump, body)) {
        log << label << " missing rigid body" << std::endl;
        return false;
    }
    int vertices = 0, materials = 0;
    unsigned textures = 0;
    bool valid = true;
    for (int i = 1; i < 17; ++i) {
        auto* geometry = RpAtomicGetGeometry(body.atomics[i]);
        vertices += geometry->numVertices;
        valid &= geometry->matList.numMaterials > 0;
        for (int j = 0; j < geometry->matList.numMaterials; ++j) {
            ++materials;
            auto* texture = RpMaterialGetTexture(geometry->matList.materials[j]);
            if (!texture || !RwTextureGetRaster(texture) || RwRasterGetWidth(RwTextureGetRaster(texture)) <= 0) {
                valid = false;
                continue;
            }
            const char* name = RwTextureGetName(texture);
            if (gta2k_skin::SameName(name, "blackjacket")) textures |= 1;
            else if (gta2k_skin::SameName(name, "blucombats")) textures |= 2;
            else if (gta2k_skin::SameName(name, "player128_8bit")) textures |= 4;
            else if (gta2k_skin::SameName(name, "shot_all")) textures |= 8;
            else if (gta2k_skin::SameName(name, "playa5")) textures |= 16;
            else textures |= 32;
        }
    }
    const int head = RpAtomicGetGeometry(body.atomics[12])->numVertices;
    // In a scripted prison/intro outfit the old jacket contributes its
    // head and the game supplies the uniform or gun hand. Preview is exact.
    valid &= mixed ? (head == 298 && (textures & 16)) :
        (vertices == expectedVertices && textures == expectedTextures);
    log << label << " vertices=" << vertices << " head=" << head << " materials=" << materials
        << " textureMask=" << textures << (valid ? " PASS" : " FAIL") << std::endl;
    return valid;
}

bool BetaVerifyClaude()
{
    if (!CollectionVerifying() || !CollectionFeatures::Enabled("BETA_LIVE_CHECK")) return false;
    auto& player = CWorld::Players[CWorld::PlayerInFocus];
    if (!player.m_pPed || player.m_pPed->GetModelIndex() != MI_PLAYER || !*player.m_aSkinName) return false;
    std::ofstream log("claude-smoke.txt");
    const std::string saved = player.m_aSkinName;
    const bool enabled = CollectionFeatures::BetaPlayer();
    const char* alex = "$$storyalex";
    Re3AppearanceChoice choice{};
    bool ok = Re3AppearanceDescribe(alex, choice) && choice.selectable && choice.visible &&
        Re3AppearanceAvailable(alex);
    const char* model = CollectionFeatures::PlayerOutfit(CModelInfo::GetModelInfo(MI_PLAYER)->GetModelName());
    const bool mixed = CollectionFeatures::BetaStory() && !gta2k_skin::SameName(model, "player");
    const bool intro = mixed && gta2k_skin::SameName(model, "playerx");
    log << "saved=" << saved << " e3-player=" << enabled << " model=" << model
        << " Alex selectable=" << ok << std::endl;
    // Test the spawned actor before toggling the mod or reapplying a skin.
    // Either action could hide a failed replacement during initial streaming.
    if (enabled && saved == DEFAULT_SKIN_NAME && !mixed) {
        std::ofstream initial("claude-spawn.txt");
        ok &= BetaClaudeReadback(initial, "spawn", player.m_pPed->GetClump(), 1279, 7) && bool(initial);
    }
    CollectionFeatures::BetaPlayer() = true;
    try {
        const auto inspect = [&](const char* label, RpClump* clump, int count, unsigned mask) {
            std::unique_ptr<RpClump, void(*)(RpClump*)> owned(clump, Re3AppearanceDestroy);
            return BetaClaudeReadback(log, label, clump, count, mask);
        };
        ok &= inspect("preview", Re3AppearanceCreate(DEFAULT_SKIN_NAME, true), 1279, 7);
        ok &= inspect("Alex preview", Re3AppearanceCreate(alex, true), 1936, 16);
        const auto* uniform=OutfitBody("playerp");
        const auto* opening=OutfitBody("playerx");
        ok &= uniform && inspect("playerp", BetaClaudeBody(*uniform, false), 1279, 7);
        ok &= opening && inspect("playerx", BetaClaudeBody(*opening, false), 1204, 15);
        // A disabled default can already have a skin texture cached.
        if (!enabled && saved == DEFAULT_SKIN_NAME) player.LoadPlayerSkin();
        for (const char* key : {DEFAULT_SKIN_NAME, alex, DEFAULT_SKIN_NAME}) {
            player.SetPlayerSkin(key);
            ok &= !strcmp(player.m_aSkinName, key);
            const bool old = !strcmp(key, alex);
            ok &= BetaClaudeReadback(log, old ? "Alex" : "default", player.m_pPed->GetClump(),
                old ? 1936 : (intro ? 1204 : 1279), old ? 16 : (intro ? 15 : 7), old && mixed);
        }
    } catch (...) { ok = false; }
    CollectionFeatures::BetaPlayer() = enabled;
    player.SetPlayerSkin(saved.c_str());
    ok &= saved == player.m_aSkinName;
    log << "restored=" << player.m_aSkinName << (ok ? " PASS" : " FAIL") << std::endl;
    return ok && bool(log);
}
#endif
