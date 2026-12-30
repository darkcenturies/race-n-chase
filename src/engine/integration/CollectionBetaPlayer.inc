// Only the default key uses the new set. Explicit skin keys remain owned
// by the appearance service, including the previous default (Claude Alex).
static RpClump* BetaClaudeBody(const char* body, bool preview)
{
    const auto base = std::string("collection-live/e3-player/real/") + body;
    Re3AppearancePlan actor{};
    actor.size = sizeof(actor);
    actor.flags = RE3_APPEARANCE_VALIDATE_TEXTURES;
    actor.model.kind = actor.model_textures.kind = RE3_APPEARANCE_FILE;
    actor.model.rigid = 1;
    if (base.size()+4 >= sizeof(actor.model.path)) return nil;
    strcpy(actor.model.path, (base + ".dff").c_str());
    strcpy(actor.model_textures.path, (base + ".txd").c_str());
    return CreatePlan(actor, preview);
}

RpClump* CollectionBetaPlayerClump(bool preview)
{
    if (auto* chosen = BetaClaudeBody("player", preview)) return chosen;
    // Older staged profiles contain just Alex's original pair.
    Re3AppearancePlan actor{};
    actor.size=sizeof(actor);
    actor.model.kind=actor.model_textures.kind=RE3_APPEARANCE_FILE;
    strcpy(actor.model.path,"collection-live/e3-player/player.dff");
    strcpy(actor.model_textures.path,"collection-live/e3-player/player.txd");
    return CreatePlan(actor,preview);
}

// Only the selected jacket is a preference. The streamed model name is the
// authoritative outfit, including after loading or changing skins in prison.
static RpClump* StoryActor(const char* skin, const char* model) try
{
    if (!skin || !model) return nil;
    model = CollectionFeatures::PlayerOutfit(model);
    if (gta2k_skin::SameName(model, "player")) return Re3AppearanceCreate(skin, false);
    const bool prison = gta2k_skin::SameName(model, "playerp");
    if (!prison && !gta2k_skin::SameName(model, "playerx")) return nil;
    if (CollectionFeatures::BetaPlayer() && !strcmp(skin, DEFAULT_SKIN_NAME))
        if (auto* chosen = BetaClaudeBody(prison ? "playerp" : "playerx", false)) return chosen;

    Re3AppearancePlan outfit{};
    outfit.size = sizeof(outfit);
    outfit.flags = RE3_APPEARANCE_VALIDATE_TEXTURES;
    // Prefer a complete authored outfit, including its own texture dictionary.
    Re3AppearancePlan jacket{};
    if (Plan(skin, false, jacket) && jacket.model.kind == RE3_APPEARANCE_FILE) {
        auto path = std::filesystem::path(jacket.model.path);
        path.replace_extension();
        // The San Andreas pack uses playerp/playerx instead of dashed
        // suffixes. Its complete skinned outfits cannot pass the rigid reader.
        const bool sanAndreas = gta2k_skin::SameName(skin, "$$claude1992");
        const auto stem = path.string() + (sanAndreas ? (prison ? "p" : "x") : (prison ? "-p" : "-x"));
        if (stem.size() + 4 < sizeof(outfit.model.path)) {
            outfit.model.kind = outfit.model_textures.kind = RE3_APPEARANCE_FILE;
            outfit.model.rigid = sanAndreas ? 0 : 1;
            strcpy(outfit.model.path, (stem + ".dff").c_str());
            strcpy(outfit.model_textures.path, (stem + ".txd").c_str());
            if (Present(nullptr, &outfit.model) && Present(nullptr, &outfit.model_textures))
                if (auto* paired = CreatePlan(outfit, false)) return paired;
        }
    }

    // Preserve the original scene rig. The prison body needs just the selected
    // head. The opening uses the selected jacket with the scene's right hand.
    outfit.model.kind = outfit.model_textures.kind = RE3_APPEARANCE_ARCHIVE;
    outfit.model.rigid = 1;
    strcpy(outfit.model.path, "models/gta3");
    strcpy(outfit.model_textures.path, "models/gta3");
    strcpy(outfit.model.entry, prison ? "playerp.dff" : "playerx.dff");
    strcpy(outfit.model_textures.entry, prison ? "playerp.txd" : "playerx.txd");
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
        ok &= inspect("playerp", BetaClaudeBody("playerp", false), 1279, 7);
        ok &= inspect("playerx", BetaClaudeBody("playerx", false), 1204, 15);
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
