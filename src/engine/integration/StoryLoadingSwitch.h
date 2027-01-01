#pragma once

#include "CollectionFeatures.h"
#include <filesystem>
#include <string>

namespace StoryLoadingSwitch {
// Story changes only the 24 numbered pictures. Demo packs its startup
// sequence with the loading screen, so it must retain the restart path.
inline bool Numbered(const char* name)
{
    if (!name || std::strncmp(name, "loadsc", 6) != 0) return false;
    const char* p = name + 6;
    if (*p < '1' || *p > '9') return false;
    int number = *p++ - '0';
    if (*p >= '0' && *p <= '9') number = 10 * number + (*p++ - '0');
    return !*p && number <= 25 && number != 24;
}

inline bool BlueAtLaunch()
{
    return CollectionFeatures::Component(ModData::MenuOwner("blue").c_str(), false);
}

inline std::filesystem::path alternate;
inline bool refresh = false;
inline int lastLoaded = -1;

inline bool Select(const std::filesystem::path& root, bool blue)
{
    if (!CollectionFeatures::BetaStory() || CollectionFeatures::BetaLoading()) return false;
    std::filesystem::path folder;
    if (blue != BlueAtLaunch()) {
        if (ModData::MenuOwner("loading").empty()) return false;
        folder = root / "collection-live" / ModData::MenuOwner("loading") / (blue ? "on" : "off");
        std::error_code error;
        for (int i = 1; i <= 25; ++i) {
            if (i == 24) continue;
            auto file = folder / ("loadsc" + std::to_string(i) + ".txd");
            // Blue is converted BGRA. The source is the original PC PAL8 TXD.
            if (std::filesystem::file_size(file, error) != (blue ? 1048744u : 263336u) || error)
                return false;
        }
    }
    alternate = folder;
    // LoadSplash(nil) is used as a background throughout the menus.
    // Preserve that sprite until the next real numbered request.
    refresh = true;
    return true;
}
}
