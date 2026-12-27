#pragma once

#ifdef RW_D3D11
#include "D3D11SceneMembership.h"
#include <array>
#include <functional>
#include <memory>

struct Re3ShadowOptions {
    float strength, softness, distance;
    unsigned nearSize;
};
Re3ShadowOptions Re3PixelD3D11ShadowOptions();
namespace rw::d3d11 { struct ShadowScene; }
namespace gta2k::pixel {
struct ShadowPlan;
void CaptureShadowPlan(std::shared_ptr<ShadowPlan>&);
void PrepareShadowPlan(ShadowPlan&);
std::array<gta2k::scene::CasterRegion, 4> ShadowCasterRegions(const ShadowPlan&);
void SetShadowCasterPublication(ShadowPlan&, bool allOwned, std::function<void()> await);
void AttachShadowCasters(ShadowPlan&, const std::array<std::shared_ptr<const rw::d3d11::ShadowScene>, 4>&);
void SelectShadowPlan(std::shared_ptr<const ShadowPlan>);
void DiscardShadowPlanning();
}
std::unique_ptr<rw::d3d11::SceneRenderTask> Re3PixelD3D11CaptureShadows(bool enabled);
void Re3PixelD3D11Shadows(bool enabled);
#endif
