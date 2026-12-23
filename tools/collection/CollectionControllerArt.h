#pragma once
#include "CollectionFeatures.h"
#include <filesystem>
#include <string>

namespace CollectionControllerArt {
inline const char*& Variant()
{
    static const char* variant = []() -> const char* {
        const wchar_t* root = _wgetenv(L"GTA_COLLECTION_MOD_MENU");
        if (!root || !CollectionFeatures::Enabled("GTA_COLLECTION_NATIVE_GTA2000")) return nullptr;
        const auto staged = std::filesystem::path(root) / "collection-live/world-controls/on/pcbtns.txd";
        if (!std::filesystem::is_regular_file(staged)) return nullptr;
        return CollectionFeatures::Component("world-controls", false) ? "on" : "off";
    }();
    return variant;
}
inline const char* Resolve(const char* requested)
{
    if (!requested || !Variant()) return requested;
    static thread_local std::string path;
    path = (std::filesystem::path("collection-live/world-controls") / Variant() /
            std::filesystem::path(requested).filename()).generic_string();
    return path.c_str();
}
}
