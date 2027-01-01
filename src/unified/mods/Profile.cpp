#include "Profile.h"
#include "PluginImage.h"
#include <algorithm>
#include <charconv>
#include <fstream>
#include <stdexcept>

namespace rnc::unified {
namespace fs = std::filesystem;
namespace {
using Error = std::runtime_error;

std::string trim(const std::string& value) {
    auto first = value.find_first_not_of(" \t\r");
    return first == std::string::npos ? "" :
        value.substr(first, value.find_last_not_of(" \t\r") - first + 1);
}

std::string lower(std::string text) {
    for (auto& ch : text)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
    return text;
}

void checkComponent(const std::wstring& label) {
    if (label.empty() || label.front() == ' ' || label.back() == ' ' || label.back() == '.' ||
        label.find_first_of(L"<>:\"/\\|?*") != std::wstring::npos ||
        std::any_of(label.begin(), label.end(), [](wchar_t c) { return c < 32; }))
        throw Error("Invalid profile path component");
    auto stem = label.substr(0, label.find(L'.'));
    while (!stem.empty() && stem.back() == ' ') stem.pop_back();
    if (!_wcsicmp(stem.c_str(), L"CON") || !_wcsicmp(stem.c_str(), L"NUL") ||
        !_wcsicmp(stem.c_str(), L"PRN") || !_wcsicmp(stem.c_str(), L"AUX") ||
        !_wcsicmp(stem.c_str(), L"CONIN$") || !_wcsicmp(stem.c_str(), L"CONOUT$") ||
        (stem.size() == 4 && (!_wcsnicmp(stem.c_str(), L"COM", 3) ||
                              !_wcsnicmp(stem.c_str(), L"LPT", 3)) &&
         std::wcschr(L"0123456789\u00b9\u00b2\u00b3", stem[3])))
        throw Error("Reserved device name in profile path");
}

// Check every component, including the profiles directory. A junction or
// symlink would otherwise turn a relative entry into an external path.
fs::path child(const fs::path& base, const fs::path& relative) {
    if (relative.empty() || relative.has_root_path()) throw Error("Expected a relative profile path");
    auto path = base;
    for (const auto& part : relative) {
        checkComponent(part.native());
        path /= part;
        DWORD attr = GetFileAttributesW(path.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES) throw Error("Missing profile path: " + path.u8string());
        if (attr & FILE_ATTRIBUTE_REPARSE_POINT)
            throw Error("Profile paths cannot contain links or junctions");
    }
    return path;
}

fs::path file(const fs::path& base, const fs::path& relative) {
    auto path = child(base, relative);
    if (!fs::is_regular_file(path)) throw Error("Expected a regular profile file");
    return path;
}

uint32_t number(const std::string& input, uint32_t minimum, uint32_t maximum) {
    uint32_t n = 0;
    const auto end = input.data() + input.size();
    auto result = std::from_chars(input.data(), end, n);
    if (result.ec != std::errc{} || result.ptr != end || n < minimum || n > maximum)
        throw Error("Expected an integer between " + std::to_string(minimum) +
                    " and " + std::to_string(maximum));
    return n;
}

// RncModuleV1 identifies a provider, not a lifecycle ABI. Bind only the
// documented, independent FrameLimit call when a profile requests a preset.
const fs::path* frameProvider(const Profile& profile) {
    if (profile.fpsPreset.has_value() != !profile.fpsProvider.empty())
        throw Error("Specify fps_provider and fps_preset together");
    if (!profile.fpsPreset) return nullptr;
    if (profile.fpsLimit || *profile.fpsPreset > 4)
        throw Error("Invalid frame preset or conflicting rate");
    for (const auto& path : profile.plugins)
        if (!_wcsicmp(path.c_str(), profile.fpsProvider.c_str())) return &path;
    throw Error("fps_provider must match an enabled plugin");
}

uint32_t frameLimit(const fs::path& path, unsigned index) {
    auto library = detail::loadChecked(path, {"RncModuleV1", "FrameLimit"});
    const auto identify = reinterpret_cast<const char* (*)()>(
        GetProcAddress(library.get(), "RncModuleV1"));
    const auto limit = reinterpret_cast<int (*)(unsigned)>(
        GetProcAddress(library.get(), "FrameLimit"));
    const auto name = identify ? identify() : nullptr;
    if (!name || std::strcmp(name, "FusionFix") || !limit)
        throw Error("Unexpected frame preset provider");
    const auto fps = limit(index);
    if (fps < 0 || fps > 10000) throw Error("Invalid frame preset result");
    return static_cast<uint32_t>(fps);
}
} // namespace

Profile readProfile(const fs::path& install, const std::wstring& name) {
    Profile result;
    if (name.empty()) return result;
    checkComponent(name);
    result.root = child(fs::absolute(install), fs::path("profiles") / name);
    result.name = fs::path(name).u8string();
    std::ifstream input(file(result.root, "profile.ini"), std::ios::binary);
    if (!input) throw Error("Cannot read profile.ini");

    std::vector<fs::path> listed;
    bool sawFps = false;
    std::string section, line;
    unsigned lineNo = 0;
    while (std::getline(input, line)) {
        ++lineNo;
        try {
            if (lineNo == 1 && line.compare(0, 3, "\xef\xbb\xbf") == 0) line.erase(0, 3);
            if (line.find('\0') != std::string::npos) throw Error("Unexpected null byte");
            line = trim(line);
            if (line.empty() || line[0] == ';' || line[0] == '#') continue;
            if (line.front() == '[' && line.back() == ']') {
                section = lower(trim(line.substr(1, line.size() - 2)));
                if (section != "plugins" && section != "render" && section != "timing")
                    throw Error("Unknown profile section");
                continue;
            }
            const auto eq = line.find('=');
            if (eq == std::string::npos) throw Error("Expected key=value");
            const auto key = trim(line.substr(0, eq));
            const auto value = trim(line.substr(eq + 1));
            if (section == "plugins") {
                auto path = fs::u8path(key).make_preferred();
                if (path.has_root_path() || !isPluginPath(path))
                    throw Error("Expected a relative .dll or .asi plugin path");
                for (const auto& part : path) checkComponent(part.native());
                for (const auto& previous : listed)
                    if (!_wcsicmp(path.c_str(), previous.c_str())) throw Error("Duplicate plugin");
                listed.push_back(path);
                if (value == "1") result.plugins.push_back(file(result.root, path));
                else if (value != "0") throw Error("Plugin selection must be 1 or 0");
            } else if (section == "render" && lower(key) == "file" && result.renderSettings.empty()) {
                result.renderSettings = file(result.root, fs::u8path(value));
            } else if (section == "timing" && lower(key) == "fps_limit" && !sawFps) {
                result.fpsLimit = number(value, 0, 10000);
                sawFps = true;
            } else if (section == "timing" && lower(key) == "fps_preset" && !sawFps) {
                result.fpsPreset = number(value, 0, 4);
                sawFps = true;
            } else if (section == "timing" && lower(key) == "fps_provider" && result.fpsProvider.empty()) {
                result.fpsProvider = file(result.root, fs::u8path(value));
                if (!isPluginPath(result.fpsProvider)) throw Error("Expected a .dll or .asi provider");
            } else if (section == "timing" && lower(key) == "logic_hz" && !result.logicHz) {
                result.logicHz = number(value, 1, 10000);
            } else if (section == "timing" && lower(key) == "max_steps" && !result.maxSteps) {
                result.maxSteps = number(value, 1, 100);
            } else {
                throw Error("Unknown or duplicate profile setting");
            }
        } catch (const std::exception& e) {
            throw Error("profile.ini line " + std::to_string(lineNo) + ": " + e.what());
        }
    }
    if (input.bad()) throw Error("Error reading profile.ini");
    if (bool(result.logicHz) != bool(result.maxSteps))
        throw Error("Specify logic_hz and max_steps together");
    frameProvider(result);
    return result;
}

void PluginSet::load(const Profile& profile, uint32_t gameId, const fs::path& data,
                     const fs::path& user, bool strict, const RncWorldState* world) {
    if (!empty()) throw Error("Plugin set already active");
    if (gameId < RNC_GAME_III || gameId > RNC_GAME_VCS) throw Error("Unknown game");
    // Reject aliases and repeated explicit selections before starting anything.
    for (auto it = profile.plugins.begin(); it != profile.plugins.end(); ++it) {
        if (!it->is_absolute() || !isPluginPath(*it) ||
            it->native().find(L'\0') != std::wstring::npos || !fs::is_regular_file(*it))
            throw Error("Invalid or missing plugin: " + it->u8string());
        for (auto prev = profile.plugins.begin(); prev != it; ++prev)
            if (fs::equivalent(*it, *prev)) throw Error("Duplicate plugin: " + it->u8string());
    }
    PluginSet pending;
    const auto provider = frameProvider(profile);
    const auto fps = provider ? frameLimit(*provider, *profile.fpsPreset) : profile.fpsLimit;
    for (const auto& path : profile.plugins) {
        if (&path == provider) continue; // One-shot query, no frame callbacks.
        pending.plugins_.push_back(std::make_unique<PluginHost>());
        auto& host = *pending.plugins_.back();
        if (host.load(path, gameId, data, user, profile.name, profile.root,
                      profile.renderSettings, fps, profile.logicHz, profile.maxSteps, world))
            continue;
        if (strict || !host.unsupported()) throw Error(path.u8string() + ": " + host.error());
        pending.plugins_.pop_back();
    }
    plugins_.swap(pending.plugins_);
    fpsLimit_ = fps;
}

void PluginSet::frame() {
    for (auto& host : plugins_) host->frame();
}

void PluginSet::unload() {
    while (!plugins_.empty()) plugins_.pop_back();
    fpsLimit_ = 0;
}

} // namespace rnc::unified
