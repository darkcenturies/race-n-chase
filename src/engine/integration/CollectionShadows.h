#pragma once
#include "CollectionFeatures.h"
#include "ShadowHost.h"
#include <algorithm>
#include <cmath>

namespace CollectionShadows {
inline bool Active()
{
    static const bool active = CollectionFeatures::Enabled("GTA_COLLECTION_BETA_STORY") &&
                               !CollectionFeatures::Enabled("GTA_COLLECTION_NATIVE_GTA2000");
    return active;
}
// Keep the service alive for settings and shutdown while rendering is suspended.
#ifdef RW_D3D9
bool PixelEnabled();
#else
inline bool PixelEnabled() { return false; }
#endif
inline bool Rendering() { return Active() && PixelEnabled(); }
inline float distance = 1.f;
inline void Apply(int style, float scale, float limit)
{
    if (!Active()) return;
    Re3ShadowSetMode(style >= 0 && style <= 2 ? style : 2);
    distance = std::isfinite(scale) ? std::clamp(scale, 1.f, 8.f) : 1.f;
    Re3ShadowSetBudget(limit);
}
inline void Defaults() { Apply(2, 1.f, 1024.f); }
}
