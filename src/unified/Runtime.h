#pragma once
#include "mods/Profile.h"
#include <string>

namespace rnc::unified {
struct RenderSettings {
    std::string grade, glow;
    bool binds = false;
};
RenderSettings readRenderSettings(const std::filesystem::path& file);
void configureLayer(const std::filesystem::path& root, const Profile& profile,
                    const RenderSettings& settings, bool relay);
}
