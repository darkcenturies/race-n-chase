#pragma once

#include <cmath>
#include <cstring>

namespace gta2k::pixel {
inline unsigned BuildingSeed(float x, float y)
{
    return static_cast<unsigned char>(int(std::floor(x*.5f))*47 + int(std::floor(y*.5f))*53);
}

inline constexpr float HiddenWindowCard = -5.f;
struct WindowColor { float red, green, blue; };
struct WindowAppearance {
    bool overlay = false;
    WindowColor color{1.f, 1.f, 1.f};
    bool measuredReplacement = false;
};

bool IsWindowOverlay(const char* name);
bool HasMeasuredWindowReplacement(const char* name);
WindowColor WindowTint(const char* name);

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
