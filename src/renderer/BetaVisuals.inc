// Included in D3D9 postfx.cpp. Keep shader ownership with Open/Close. During
// a menu change only publish a shader after all its inputs are available.
#include "BetaPress.h"

#include "ModData.h"
#include "RncColourShader.h"
namespace ColourHost {
static Provider* providers() {
    static auto items=[] {
        std::vector<Provider> providers;
        for(const auto& row : ModData::NativeModules())
            providers.push_back({row[1].c_str(),row[2].c_str(),nullptr});
        providers.push_back({nullptr,nullptr,nullptr});
        return providers;
    }();
    return items.data();
}
static void* active() {
    return choose(providers(),
        [](const char* id){return CollectionFeatures::Component(id,false);},
        RncPlugin::resolve<Program>,rw::d3d::createPixelShader);
}
}

#include "ColourPreset.h"
#include "PresetGrade.inc"

namespace rw { namespace d3d9 { void* betaTiles = nil; } }
extern bool BetaLightGlowsEnabled();
extern bool BetaNoLightStreaks();
extern bool BetaHeadlightFlaresEnabled();
static void *betaGrade, *betaCloud, *betaTileShader;
static bool betaFilterEnabled;
static ColourPreset colourPreset;
static void* presetShader;

static void* ActiveColourGrade() {
    return betaFilterEnabled ? betaGrade : presetShader;
}
static unsigned betaGradeFrames;

bool BetaColourFilterMatches(bool enabled)
{
    return CollectionFeatures::FeatureEnabled("ColourFilter") == enabled &&
        betaFilterEnabled == enabled && (!enabled || (betaGrade && betaCloud));
}

bool BetaVisualMatches(const char* id, bool enabled)
{
    if (!id || !*id || CollectionFeatures::Component(id, false) != enabled) return false;
    if (!strcmp(id, CollectionFeatures::FeatureOwner("ColourFilter"))) return BetaColourFilterMatches(enabled);
    if (!strcmp(id, CollectionFeatures::FeatureOwner("TileLighting")))
        return enabled ? betaTileShader && rw::d3d9::betaTiles == betaTileShader : !rw::d3d9::betaTiles;
    if (!strcmp(id, CollectionFeatures::FeatureOwner("Doors"))) return BetaPress::Doors() == enabled;
    if (!strcmp(id, CollectionFeatures::FeatureOwner("Blast"))) return BetaPress::Blast() == enabled;
    if (!strcmp(id, CollectionFeatures::FeatureOwner("Heads"))) return BetaPress::Heads() == enabled;
    if (!strcmp(id, CollectionFeatures::FeatureOwner("Blood"))) return BetaPress::Blood() == enabled;
    if (!strcmp(id, CollectionFeatures::FeatureOwner("Walk"))) return BetaPress::Walk() == enabled;
    if (!strcmp(id, CollectionFeatures::FeatureOwner("VehicleHorn"))) return BetaPress::Enabled(id) == enabled;
    if (!strcmp(id, CollectionFeatures::FeatureOwner("Recoil"))) return BetaPress::Recoil() == enabled;
    if (!strcmp(id, CollectionFeatures::FeatureOwner("HeadlightFlares"))) return BetaHeadlightFlaresEnabled() == enabled;
    if (!strcmp(id, CollectionFeatures::FeatureOwner("FixtureGlows"))) return BetaLightGlowsEnabled() == enabled;
    if (!strcmp(id, CollectionFeatures::FeatureOwner("LightStreakSuppression"))) return BetaNoLightStreaks() == enabled;
    return false;
}

bool BetaApplyVisual(const char* id, bool enabled)
{
    if (!id || !*id || CollectionFeatures::Component(id, false) != enabled) return false;
    if (!strcmp(id, CollectionFeatures::FeatureOwner("ColourFilter"))) {
        if (enabled) {
            static auto grade=RncPlugin::resolve<const BYTE*(*)(bool)>("ColorFilter","Shader");
            if(!grade) return false;
            if (!betaGrade) betaGrade = rw::d3d::createPixelShader(const_cast<BYTE*>(grade(false)));
            if (!betaCloud) betaCloud = rw::d3d::createPixelShader(const_cast<BYTE*>(grade(true)));
            if (!betaGrade || !betaCloud) return false;
        }
        betaFilterEnabled = enabled;
    } else if (!strcmp(id, CollectionFeatures::FeatureOwner("TileLighting"))) {
        static auto tiles=RncPlugin::resolve<const BYTE*(*)()>("LitTiles","Shader");
        if(enabled && !tiles)return false;
        if (enabled && !betaTileShader)
            betaTileShader = rw::d3d::createPixelShader(const_cast<BYTE*>(tiles()));
        rw::d3d9::betaTiles = enabled ? betaTileShader : nil;
    }
    return BetaVisualMatches(id, enabled);
}

static void BetaVisualsOpen()
{
    if (!presetShader && colourPreset.load()) {
        presetShader = rw::d3d::createPixelShader(const_cast<BYTE*>(presetCode));
        if (!presetShader) debug("Could not initialise colour filter preset\n");
    }
    for (const char* id : {CollectionFeatures::FeatureOwner("ColourFilter"), CollectionFeatures::FeatureOwner("TileLighting")})
        if (*id && !BetaApplyVisual(id, CollectionFeatures::Component(id, false)))
            debug("Could not initialise %s pixel shader\n", id);
}

static void BetaVisualsClose()
{
    ColourHost::reset(ColourHost::providers(),rw::d3d::destroyPixelShader);
    betaFilterEnabled = false;
    rw::d3d9::betaTiles = nil;
    for (auto** shader : {&betaGrade, &betaCloud, &betaTileShader, &presetShader}) {
        if (*shader) rw::d3d::destroyPixelShader(*shader);
        *shader = nil;
    }
}

#ifdef RNC_QA
unsigned BetaColourFilterFrames() { return betaGradeFrames; }
#endif

static void BetaObserveGrade()
{
#ifdef RNC_QA
    // The RenderWare wrapper always returns true. Check the actual device
    // binding immediately after the draw, before the optional sky pass.
    static const bool verify = CollectionFeatures::Enabled("BETA_LIVE_CHECK");
    if (!verify) return;
    IDirect3DPixelShader9* shader = nil;
    if (SUCCEEDED(rw::d3d::d3ddevice->GetPixelShader(&shader)) && shader == betaGrade)
        ++betaGradeFrames;
    if (shader) shader->Release();
#endif
}
