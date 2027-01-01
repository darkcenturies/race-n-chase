#pragma once
#include "Selector.h"
#include <functional>
#include <optional>

namespace rnc::unified {
struct Slot {
    std::filesystem::path data;
    bool player;
    std::wstring pending{};
    std::wstring action{};
    bool ready() const { return player && !data.empty(); }
    const std::wstring& status(const Selector& ui) const {
        return data.empty() ? ui.missing : player ? ui.ready : ui.unavailable;
    }
};
std::filesystem::path pickFolder(HWND);
void saveFolder(const std::filesystem::path&, const std::wstring&, const std::filesystem::path&);
struct Choice { size_t title, profile; };
using Locate = std::function<void(HWND, size_t)>;
std::optional<Choice> showShelf(const std::filesystem::path&, const Selector&,
    const std::vector<Slot>&, const std::vector<std::wstring>&, const Locate&);
}
