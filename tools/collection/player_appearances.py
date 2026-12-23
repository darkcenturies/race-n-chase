"""Use Extended's character catalogue and native preview in every re3 profile."""

from pathlib import Path


def bind(source, edit):
    root = Path(__file__).resolve().parents[2] / "src"
    bundled = source / "src/extras/collection-appearance"
    for name in (
        "val/AppearanceModule.cpp", "val/AppearanceModule.h", "val/OptionalMod.h",
        "val/PreviewModule.cpp", "val/PreviewModule.h", "val/CharacterMath.h",
        "mod_api/AppearanceService.h", "mod_api/CharacterService.h",
        "ExtendedGripMath.h", "ExtendedBindPose.h",
        "source/ClassicSkins.h", "source/DevelopmentSkins.h", "source/CatalinaOutfits.h",
        "source/SkinPresentation.h", "source/UiPalette.h", "source/PreviewIdle.h",
        "source/PlayerSetupLayout.h", "source/MenuStyle.h", "source/FrontendViewport.h",
        "source/MenuExtrasLogic.h",
    ):
        target = bundled / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes((root / name).read_bytes())
    # Extend the shared service, leaving standalone campaign policy unchanged.
    (bundled / "val/StoryClaude.inc").write_bytes(Path(__file__).with_name("StoryClaude.inc").read_bytes())
    policy = "extras/collection-appearance/val/AppearanceModule.cpp"
    edit(policy, '#include <string>', '#include <string>\n#include <cstdlib>\n#include <fstream>\n#include <sstream>\n#include <vector>')
    edit(policy, 'uint32_t Builtin(void*,const char* skin){',
         '#include "StoryClaude.inc"\nuint32_t Builtin(void*,const char* skin){\n'
         '    if(StoryChoice(skin))return 1;')
    edit(policy, '    const auto* outfit=gta2k_skin::FindCatalinaOutfit(skin);',
         '    if(const auto* choice=StoryChoice(skin)){StoryPlan(*choice,p);*out=p;return 1;}\n'
         '    const auto* outfit=gta2k_skin::FindCatalinaOutfit(skin);')
    edit(policy, '    if(Eq(key,"player") || !SkinPackEnabled(key))',
         '    if(!Eq(key,Default))value.order+=uint32_t(StoryChoices().size());\n'
         '    if(const auto* choice=StoryChoice(key)){Copy(value.label,choice->label);'
         'value.order=1+uint32_t(choice-StoryChoices().data());value.visible=value.selectable=1;}\n'
         '    if(StoryActive() && (Eq(key,"$$claudealpha") || Eq(key,"$$claudealphav2") || '
         'Eq(key,"$$claudebeta") || Eq(key,"$$storyv2") || Eq(key,"$$claudeprison") || '
         'Eq(key,"$$rdclaude") || Eq(key,"$$catprison")))value.visible=value.selectable=0;\n'
         '    if(Eq(key,"player") || !SkinPackEnabled(key))')
    edit(policy, 'uint32_t Choice(void*,uint32_t index,Re3AppearanceChoice* out){',
         'uint32_t Choice(void*,uint32_t index,Re3AppearanceChoice* out){\n'
         '    if(index<StoryChoices().size())return Describe(nullptr,StoryChoices()[index].key.c_str(),out);\n'
         '    index-=uint32_t(StoryChoices().size());\n    ')
    edit("core/Frontend.cpp", 'strncpy(skin->skinNameDisplayed,description.label,sizeof(skin->skinNameDisplayed)-1);',
         'strncpy(skin->skinNameDisplayed, (CollectionFeatures::BetaStory() || CollectionFeatures::IiiBeta()) && '
         'CollectionFeatures::BetaPlayer() && !strcmp(skin->skinNameOriginal,DEFAULT_SKIN_NAME) ? '
         '"Claude (Default)" : description.label,sizeof(skin->skinNameDisplayed)-1);')
    # Keep one policy instance for enumeration, textures and preview animation.
    with (bundled / "val/AppearanceModule.cpp").open("a", encoding="utf-8") as file:
        file.write("""
const Re3AppearanceService* CollectionAppearanceService()
{
    const wchar_t* root = _wgetenv(L"GTA_COLLECTION_MOD_MENU");
    if (!root || !*root) return nullptr;
    static const auto* catalogue = [root] {
        CampaignAppearanceStart(std::filesystem::path(root));
        return CampaignAppearanceApi();
    }();
    return catalogue;
}
""")
    declaration = "extern const Re3AppearanceService* CollectionAppearanceService();"
    appearance = "extras/AppearanceHost.cpp"
    edit(appearance, '#include "AppearanceHost.h"', '#include "AppearanceHost.h"\n'
         '#define COLLECTION_SHARED_APPEARANCES\n#include "CollectionFeatures.h"\n' + declaration)
    preview = "extras/PreviewHost.cpp"
    edit(preview, 'const Re3AppearanceService* Service(){',
         declaration + '\nconst Re3AppearanceService* Service(){\n'
         '    if(const auto* api=::CollectionAppearanceService())return api;')
    # The collection has no campaign bind-pose provider. Freezing the initial
    # zero offsets collapses the SA rigs. Let the native animation callback
    # apply the per-bone rest positions it computed from the inverse bind.
    edit(preview, 'if(IsClumpSkinned(clump))data->frames[i].flag|=AnimBlendFrameData::IGNORE_TRANSLATION;',
         'if(skinned && !CollectionFeatures::BetaStory() && !CollectionFeatures::IiiDemo())'
         'data->frames[i].flag|=AnimBlendFrameData::IGNORE_TRANSLATION;')
    edit(preview, '#include "NodeName.h"', '#include "NodeName.h"\n#include "CollectionFeatures.h"')
    # The declaration needs external linkage outside the anonymous namespace.
    edit(preview, 'namespace {\n' + declaration, declaration + '\nnamespace {')
    (source / "src/extras/CollectionBetaPlayer.inc").write_bytes(
        Path(__file__).with_name("CollectionBetaPlayer.inc").read_bytes())
    anchor = 'RpClump* Re3AppearanceCreate(const char* skin,bool preview) try {'
    edit(appearance, anchor, '#include "CollectionBetaPlayer.inc"\n' + anchor +
         '\n    if(CollectionFeatures::BetaPlayer() && skin && !strcmp(skin,DEFAULT_SKIN_NAME))'
         '\n        return CollectionBetaPlayerClump(preview);\n    ')
    # Apply both dress transitions once, during SetModelIndex. The separate
    # script hook selects a campaign-specific outfit outside Beta Story.
    edit("peds/Ped.cpp", '#include "AppearanceHost.h"', '#include "AppearanceHost.h"\n#include "CollectionFeatures.h"')
    edit("peds/Ped.cpp", 'if(mi==MI_PLAYER && !strcasecmp(CModelInfo::GetModelInfo(mi)->GetModelName(),"player"))',
         'if(mi==MI_PLAYER && (!strcasecmp(CModelInfo::GetModelInfo(mi)->GetModelName(),"player") ||\n'
         '        (CollectionFeatures::BetaStory() && !strcasecmp(CModelInfo::GetModelInfo(mi)->GetModelName(),"playerp"))))')
    edit("control/Script4.cpp", '#include "AppearanceHost.h"', '#include "AppearanceHost.h"\n#include "CollectionFeatures.h"')
    edit("control/Script4.cpp", 'if(pPed->IsPlayer())re3OpeningDress=',
         'if(pPed->IsPlayer() && !CollectionFeatures::BetaStory())re3OpeningDress=')
    edit(appearance, 'auto replacement=Re3AppearanceCreate(skin,false);',
         'auto replacement=CollectionFeatures::BetaStory() ? '
         'StoryActor(skin,CModelInfo::GetModelInfo(MI_PLAYER)->GetModelName()) : Re3AppearanceCreate(skin,false);')
    edit(appearance, 'if(!ScenePlan(RE3_APPEARANCE_SCENE_PLAYER,model->GetModelName(),'
         'CWorld::Players[CWorld::PlayerInFocus].m_aSkinName,plan))return nil;\n'
         '    auto* clump=CreatePlan(plan,false);',
         'const auto* skin=CWorld::Players[CWorld::PlayerInFocus].m_aSkinName;\n'
         '    RpClump* clump=nil;\n'
         '    if(CollectionFeatures::BetaStory())clump=StoryActor(skin,model->GetModelName());\n'
         '    else if(ScenePlan(RE3_APPEARANCE_SCENE_PLAYER,model->GetModelName(),skin,plan))clump=CreatePlan(plan,false);\n    ')
    edit("core/Frontend.cpp", "if(Re3AppearanceBuiltin(m_pSelectedSkin->skinNameOriginal))continue;",
         "if(!strcmp(m_pSelectedSkin->skinNameOriginal,DEFAULT_SKIN_NAME) || "
         "Re3AppearanceBuiltin(m_pSelectedSkin->skinNameOriginal))continue;")
    info = "core/PlayerInfo.cpp"
    edit(info, "if (CollectionFeatures::IiiBeta()) {",
         "if (CollectionFeatures::BetaPlayer() && !strcmp(m_aSkinName,DEFAULT_SKIN_NAME)) {")
    edit(info, 'if(!preview || !player || !m_pSkinTexture || (builtin && strcmp(RwTextureGetName(m_pSkinTexture),m_aSkinName)))',
         'const bool usesModelTextures=CollectionFeatures::BetaPlayer() && !strcmp(m_aSkinName,DEFAULT_SKIN_NAME);\n'
         '    if(!preview || !player || (!usesModelTextures && (!m_pSkinTexture || '
         '(builtin && strcmp(RwTextureGetName(m_pSkinTexture),m_aSkinName)))))')
