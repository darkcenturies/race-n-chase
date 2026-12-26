#pragma once

#include <cmath>
#include <cstring>

namespace gta2k::pixel {
inline unsigned BuildingSeed(float x, float y)
{
    return static_cast<unsigned char>(int(std::floor(x*.5f))*47 + int(std::floor(y*.5f))*53);
}

inline bool IsWindowOverlay(const char* name)
{
    // Separate timed light overlays in the selected campaign IDE. white64
    // elsewhere is ordinary paint, not an emission classification.
    static constexpr const char* overlays[]={"comlights01","comlights03","comlights04","comlights05","comlights06","comlights07","comlights08","comlights09",
        "comlights_top01","comlights_top02","comlights_top04","comlights_top05","block4_scplights","flatironlt","flatironlt01","flatironlt02",
        "sublightsb","inwindows11","indwindows2","indhibuild2_lights","indmd2_lights",
        "gtw_buildlights01","gtw_buildlights02","gtw_buildlights03","gtw_buildlights04",
        "gtw_buildlights05","gtw_buildlights06","gtw_buildlights07","gtw_buildlights08",
        "LOD_buildlights01","LOD_buildlights02","LOD_buildlights05","LOD_buildlights06","LOD_buildlights07"};
    // Reject ordinary models before running every window-name comparison.
    // The mask is built from the same list. Collisions still take the exact path.
    static constexpr auto bit=[](const char* text){
        unsigned key=0;
        for(unsigned i=0;i<6 && text[i];++i)key=key*33u+static_cast<unsigned char>(text[i]);
        return 1ull << (key&63u);
    };
    static constexpr auto mask=[](){
        unsigned long long value=0;
        for(const auto* overlay:overlays)value|=bit(overlay);
        return value;
    }();
    if(!(bit(name)&mask))return false;
    for(const auto* overlay:overlays)if(!std::strcmp(name,overlay))return true;
    return false;
}
inline bool HasMeasuredWindowReplacement(const char* name)
{
    // comse.ipl pairs with measured glass on both the main and LOD models.
    return std::strcmp(name, "comlights01") == 0 || std::strcmp(name, "comlights04") == 0 ||
        std::strcmp(name, "comlights06") == 0 ||
        std::strcmp(name, "comlights07") == 0 || std::strcmp(name, "comlights08") == 0 ||
        std::strcmp(name, "comlights09") == 0;
}

inline constexpr float HiddenWindowCard = -5.f;
struct WindowColor { float red, green, blue; };
struct WindowAppearance {
    bool overlay = false;
    WindowColor color{1.f, 1.f, 1.f};
    bool measuredReplacement = false;
};

inline WindowColor WindowTint(const char* name)
{
    // Retint the native card in place, keeping its textured mask and timing.
    if (std::strcmp(name, "inwindows11") == 0 || std::strcmp(name, "indwindows2") == 0)
        return {1.f, .89f, .72f};
    if (std::strncmp(name, "comlights", 9) == 0 || std::strcmp(name, "block4_scplights") == 0 ||
        std::strcmp(name, "indhibuild2_lights") == 0 || std::strcmp(name, "indmd2_lights") == 0)
        return {.88f, .94f, 1.f};
    return {1.f, .96f, .87f};
}

struct SurfaceEmission {
    int model = -1;
    unsigned seed = 0;
    bool facade = false, overlay = false;
    float tint[3]{1.f, 1.f, 1.f};
    bool measuredReplacement = false;
};

struct ResolvedEmission {
    int model = -1;
    unsigned seed = 0;
    bool facade = false;
    float night = 0.f;
    float window[4]{1.f, 1.f, 1.f, 0.f};
};

struct SurfaceFrame {
    float night = 0.f;
    bool localLights = false, atlas = false;
    ResolvedEmission Resolve(const SurfaceEmission& surface) const
    {
        ResolvedEmission value;
        if (surface.overlay && night > 0.f) {
            std::memcpy(value.window, surface.tint, sizeof(surface.tint));
            value.window[3] = atlas && surface.measuredReplacement ? HiddenWindowCard : night;
        } else if (surface.model >= 0) {
            value.window[3] = localLights ? -1.f : 0.f;
            if (night > 0.f) {
                value.model = surface.model;
                value.seed = surface.seed;
                value.night = night;
                value.facade = surface.facade && atlas;
            }
        }
        return value;
    }
};

struct BuildingSurface {
    int model = -1;
    float x{}, y{}, night{};
    unsigned seed{};
    WindowColor tint{1.f, 1.f, 1.f};
    bool overlay{}, facade{}, localLights{}, measuredReplacement{};

    void SetWindowAppearance(const WindowAppearance& appearance)
    {
        seed = BuildingSeed(x, y);
        overlay = appearance.overlay;
        measuredReplacement = appearance.measuredReplacement;
        tint = overlay ? appearance.color : WindowColor{1.f, 1.f, 1.f};
    }

    bool SamePlacement(const BuildingSurface& other) const
    {
        return model == other.model && x == other.x && y == other.y && seed == other.seed &&
            overlay == other.overlay && measuredReplacement == other.measuredReplacement && tint.red == other.tint.red &&
            tint.green == other.tint.green && tint.blue == other.tint.blue;
    }

    SurfaceEmission Describe(bool useFacade) const
    {
        return {model, seed, useFacade, overlay, {tint.red, tint.green, tint.blue}, measuredReplacement};
    }

    void Prepare(float (&window)[4], float& emission, unsigned& resolvedSeed) const
    {
        const bool litOverlay = night > 0.f && overlay;
        window[0] = litOverlay ? tint.red : 1.f;
        window[1] = litOverlay ? tint.green : 1.f;
        window[2] = litOverlay ? tint.blue : 1.f;
        window[3] = litOverlay ? (facade && measuredReplacement ? HiddenWindowCard : night) : localLights ? -1.f : 0.f;
        emission = litOverlay ? 0.f : night;
        resolvedSeed = emission > 0.f ? seed : 0;
    }
};
}
