#pragma once

#include "common.h"
#include <memory>

namespace gta2k::pixel {
struct WorldProjection {
    rw::Matrix pose{};
    rw::RawMatrix view{}, projection{};
    rw::V3d eye{}, forward{}, up{};
    rw::V2d window{}, offset{};
    float nearClip = 0.f, farClip = 0.f, fogClip = 0.f;
    bool perspective = false;
    bool valid = false;
};

WorldProjection CaptureWorldSceneProjection();
void PrepareWorldSceneProjection(WorldProjection&);
void SelectWorldSceneProjection(std::shared_ptr<const WorldProjection>);
bool MatchesWorldSceneProjection(const WorldProjection&, const WorldProjection&);
const WorldProjection& PresentedWorldProjection();
}
