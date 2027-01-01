#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include "Selector.h"
#include "mods/RncPluginApi.h"
#include <fstream>
#include <set>
#include <stdexcept>
#include <cmath>

namespace rnc::unified {
namespace fs = std::filesystem;
using namespace winrt::Windows::Data::Json;
namespace {
std::wstring field(const JsonObject& obj, const wchar_t* key) {
    std::wstring value(obj.GetNamedString(key));
    if (value.empty() || value.find(L'\0') != value.npos)
        throw std::runtime_error("Invalid selector text");
    return value;
}
// Stable data validators and plugin identifiers are part of the player ABI.
Game format(uint32_t id) {
    switch (id) {
    case RNC_GAME_III: return Game::III;
    case RNC_GAME_VC: return Game::VC;
    case RNC_GAME_SA: return Game::SA;
    case RNC_GAME_LCS: return Game::LCS;
    case RNC_GAME_VCS: return Game::VCS;
    default: throw std::runtime_error("Unknown player format");
    }
}
}
Selector readSelector(const fs::path& file) try {
    if (!fs::is_regular_file(file) || fs::file_size(file) > 65536)
        throw std::runtime_error("Missing or oversized selector.json");
    std::ifstream in(file, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), {}};
    if (!text.compare(0, 3, "\xef\xbb\xbf")) text.erase(0, 3);
    auto doc = JsonObject::Parse(winrt::to_hstring(text));
    Selector ui{field(doc,L"window"), field(doc,L"heading"), field(doc,L"hint"), field(doc,L"stock"),
                field(doc,L"missing"), field(doc,L"ready"), field(doc,L"unavailable"), {}};
    std::set<uint32_t> ids;
    std::set<std::wstring> keys;
    for (auto item : doc.GetNamedArray(L"games")) {
        auto obj = item.GetObject();
        auto n = obj.GetNamedNumber(L"id");
        if (!(n >= 1 && n <= UINT32_MAX && std::floor(n) == n))
            throw std::runtime_error("Invalid player ID");
        auto id = static_cast<uint32_t>(n);
        auto key = field(obj,L"key");
        if (key.size() > 32 || key.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789_-") != key.npos ||
            !keys.insert(key).second || !ids.insert(id).second)
            throw std::runtime_error("Invalid or duplicate player");
        Title t{format(id), id, key, field(obj,L"label"), {}, {}, {}, {}, {}, {}, {}, false};
        if (obj.HasKey(L"instructions")) t.instructions = field(obj,L"instructions");
        if (obj.HasKey(L"program")) {
            t.program = field(obj,L"program");
            if (t.program.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.") != t.program.npos ||
                fs::path(t.program).extension() != L".exe") throw std::runtime_error("Invalid player program");
        }
        if (obj.HasKey(L"artId")) {
            t.artId = field(obj,L"artId");
            if (t.artId.size() > 12 || t.artId.find_first_not_of(L"0123456789") != t.artId.npos)
                throw std::runtime_error("Invalid artwork ID");
        }
        if (obj.HasKey(L"baseProfile")) t.baseProfile = field(obj,L"baseProfile");
        if (obj.HasKey(L"classicView")) t.classicView = obj.GetNamedBoolean(L"classicView");
        if (obj.HasKey(L"openFormatModule")) {
            t.openFormatModule = field(obj,L"openFormatModule");
            if (t.openFormatModule.size() > 32 ||
                t.openFormatModule.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789_-") != t.openFormatModule.npos)
                throw std::runtime_error("Invalid alternate player module");
        }
        if (obj.HasKey(L"renderer")) {
            t.renderer = field(obj,L"renderer");
            if (t.renderer.size() > 32 || t.renderer.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789_-") != t.renderer.npos)
                throw std::runtime_error("Invalid renderer setting");
        }
        for (auto entry : obj.GetNamedArray(L"folders")) {
            std::wstring folder(entry.GetString());
            fs::path path(folder);
            if (path.empty() || path.has_root_path() || folder.find(L'\0') != folder.npos ||
                folder.find(L':') != folder.npos)
                throw std::runtime_error("Invalid discovery folder");
            for (const auto& part : path)
                if (part == L"." || part == L"..") throw std::runtime_error("Invalid folder segment");
            t.folders.push_back(path);
        }
        ui.titles.push_back(std::move(t));
    }
    if (ui.titles.empty()) throw std::runtime_error("No players configured");
    return ui;
} catch (const winrt::hresult_error&) {
    throw std::runtime_error("Invalid selector.json");
}
}
