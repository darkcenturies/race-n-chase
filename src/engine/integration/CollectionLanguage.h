#pragma once
#include "CollectionFeatures.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

namespace CollectionLanguage {
inline std::string File(const char* variant, std::string name)
{
    const wchar_t* root = _wgetenv(L"GTA_COLLECTION_MOD_MENU");
    if (!root || !*root || !variant) return {};
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    const auto& owner = ModData::MenuOwner("world-language");
    if (owner.empty()) return {};
    const auto path = std::filesystem::path(root) / "collection-live" / owner / (variant + name);
    std::error_code error;
    return std::filesystem::is_regular_file(path, error) ? path.u8string() : std::string{};
}

inline const char*& Variant()
{
    static const char* current = []() -> const char* {
        if (!CollectionFeatures::Enabled("GTA_COLLECTION_NATIVE_GTA2000")) return nullptr;
        const char* candidate = CollectionFeatures::Component(ModData::MenuOwner("world-language").c_str(), false) ? "on-" : "off-";
        return File(candidate, "english.gxt").empty() ? nullptr : candidate;
    }();
    return current;
}

inline std::string TextFile(const char* requested)
{
    const auto leaf = std::filesystem::path(requested).filename().string();
    auto file = File(Variant(), leaf);
    if (!file.empty()) return file;
    if (_stricmp(leaf.c_str(), "american.gxt") == 0) return File(Variant(), "english.gxt");
    return {};
}

inline int Locale(int selected)
{
#ifdef MORE_LANGUAGES
    if (Variant()) {
        const auto supported = [](const char* text, const char* font) {
            return !File(Variant(), text).empty() && !File(Variant(), font).empty();
        };
        if ((selected == CMenuManager::LANGUAGE_POLISH && !supported("polish.gxt", "fonts_p.txd")) ||
            (selected == CMenuManager::LANGUAGE_RUSSIAN && !supported("russian.gxt", "fonts_r.txd")) ||
            (selected == CMenuManager::LANGUAGE_JAPANESE && !supported("japanese.gxt", "fonts_j.txd")))
            return CMenuManager::LANGUAGE_AMERICAN;
    }
#endif
    return selected;
}
}
