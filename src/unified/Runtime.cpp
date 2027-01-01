#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "Runtime.h"
#include "render/Options.h"
#include <fstream>
#include <set>
#include <stdexcept>
#include <memory>
#include <cstdlib>

namespace rnc::unified {
namespace fs = std::filesystem;
namespace {
std::string trim(std::string text) {
    auto begin = text.find_first_not_of(" \t\r");
    return begin == text.npos ? "" : text.substr(begin, text.find_last_not_of(" \t\r") - begin + 1);
}
void set(const wchar_t* name, const std::wstring& value) {
    if (_wputenv_s(name, value.c_str())) throw std::runtime_error("Cannot set render environment");
}
std::wstring suffix(const wchar_t* name) {
    wchar_t value[32768]{};
    auto n = GetEnvironmentVariableW(name, value, 32768);
    if (n >= 32768) throw std::runtime_error("Vulkan environment too long");
    return n ? std::wstring(L";") + value : std::wstring();
}
}
RenderSettings readRenderSettings(const fs::path& file) {
    RenderSettings r;
    if (file.empty()) return r;
    if (fs::file_size(file) > 65536) throw std::runtime_error("Oversized renderer settings file");
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open renderer settings");
    std::string line;
    std::set<std::string> seen;
    bool section = false;
    while (std::getline(in, line)) {
        if (!line.compare(0, 3, "\xef\xbb\xbf")) line.erase(0, 3);
        line = trim(line);
        if (line.empty() || line.front() == '#' || line.front() == ';') continue;
        if (line == "[vulkan]") { section = true; continue; }
        auto pos = line.find('=');
        auto key = trim(line.substr(0, pos));
        if (!section || pos == line.npos || !seen.insert(key).second || line.find('\0') != line.npos)
            throw std::runtime_error("Invalid renderer settings");
        auto value = trim(line.substr(pos + 1));
        if (value.empty() || value.size() >= 128) throw std::runtime_error("Invalid Vulkan value");
        if (key == "grade") r.grade = value;
        else if (key == "glow") r.glow = value;
        else if (key == "reuse_binds" && (value == "1" || value == "0")) r.binds = value == "1";
        else throw std::runtime_error("Invalid Vulkan setting: " + key);
    }
    bool valid = false;
    rnc::render::settings(r.grade, r.glow, &valid);
    if (!valid || in.bad() || !section) throw std::runtime_error("Invalid Vulkan settings file");
    return r;
}

void configureLayer(const fs::path& root, const Profile& profile, const RenderSettings& settings,
                    bool relay) {
    if (!relay && !profile.fpsLimit && !settings.binds &&
        !rnc::render::settings(settings.grade, settings.glow).enabled()) return;
    auto folder = root / "render";
    if (!fs::is_regular_file(folder / "RncRender.json") ||
        !fs::is_regular_file(folder / "RncRender.dll") || folder.native().find(';') != std::wstring::npos)
        throw std::runtime_error("Missing or unusable shared Vulkan layer");
    // VK_ADD_LAYER_PATH keeps system and SDK layer discovery available unless
    // the caller already set VK_LAYER_PATH (which takes precedence).
    auto key = GetEnvironmentVariableW(L"VK_LAYER_PATH", nullptr, 0) ? L"VK_LAYER_PATH" : L"VK_ADD_LAYER_PATH";
    set(key, folder.native() + suffix(key));
    set(L"VK_INSTANCE_LAYERS", L"VK_LAYER_RNC_shared" + suffix(L"VK_INSTANCE_LAYERS"));
    set(L"RNC_FPS_LIMIT", std::to_wstring(profile.fpsLimit));
    set(L"RNC_RENDER_GRADE", fs::u8path(settings.grade).native());
    set(L"RNC_RENDER_GLOW", fs::u8path(settings.glow).native());
    set(L"RNC_VK_BINDS", settings.binds ? L"1" : L"0");
}
}
