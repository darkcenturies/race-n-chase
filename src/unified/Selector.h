#pragma once
#include "GameData.h"
#include <vector>
#include <cstdint>

namespace rnc::unified {
struct Title {
    Game game;
    uint32_t id;
    std::wstring key, label, baseProfile;
    std::vector<std::filesystem::path> folders;
    std::wstring instructions, program, artId, openFormatModule, renderer;
    bool classicView = false;
};
struct Selector {
    std::wstring window, heading, hint, stock, missing, ready, unavailable;
    std::vector<Title> titles;
};
Selector readSelector(const std::filesystem::path& file);
std::filesystem::path discover(Game, const std::filesystem::path&, const wchar_t*,
                              const std::vector<std::filesystem::path>& folders = {});
}
