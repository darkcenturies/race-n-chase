#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include "Catalog.h"
#include "../../unified/Selector.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <stdexcept>

namespace rnc::chapters {
namespace fs = std::filesystem;
namespace {
using Error = std::runtime_error;
using namespace winrt::Windows::Data::Json;
using unified::Game;

// These are supported file formats. Chapter names, order, choices and
// discovery locations belong to the catalog.
struct Layout {
    Game kind;
    const char* script;
};
Layout layout(const std::wstring& format) {
    if (format == L"iii-pc") return {Game::III, "data/main.scm"};
    if (format == L"vc-pc") return {Game::VC, "data/main.scm"};
    if (format == L"sa-pc") return {Game::SA, "data/script/main.scm"};
    if (format == L"lcs-pc") return {Game::LCS, "data/main.scm"};
    if (format == L"vcs-disc") return {Game::VCS, "MAIN.SCM"};
    throw Error("Unsupported chapter data format");
}

void component(const std::wstring& name) {
    if (name.empty() || name.front() == ' ' || name.back() == ' ' || name.back() == '.' ||
        name.find_first_of(L"<>:\"/\\|?*") != name.npos ||
        std::any_of(name.begin(), name.end(), [](wchar_t c) { return c < 32; }))
        throw Error("Invalid chapter path component: " + fs::path(name).u8string());
    auto stem = name.substr(0, name.find('.'));
    while (!stem.empty() && stem.back() == ' ') stem.pop_back();
    if (!_wcsicmp(stem.c_str(), L"CON") || !_wcsicmp(stem.c_str(), L"NUL") ||
        !_wcsicmp(stem.c_str(), L"AUX") || !_wcsicmp(stem.c_str(), L"PRN") ||
        !_wcsicmp(stem.c_str(), L"CONIN$") || !_wcsicmp(stem.c_str(), L"CONOUT$") ||
        (stem.size() == 4 && (!_wcsnicmp(stem.c_str(), L"COM", 3) ||
         !_wcsnicmp(stem.c_str(), L"LPT", 3)) &&
         std::wcschr(L"0123456789\u00b9\u00b2\u00b3", stem[3])))
        throw Error("Reserved device name in chapter path");
}

void checkKey(const std::wstring& key) {
    component(key);
    if (key.size() > 32 || key.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789_-") != key.npos)
        throw Error("Invalid chapter key");
}

void relativeName(const fs::path& path) {
    if (path.empty() || path.has_root_path()) throw Error("Expected a relative chapter path");
    for (const auto& part : path) component(part.native());
}

// Never follow directory junctions into another chapter or a remote share.
// Missing tails are permitted only for not-yet-created user directories.
bool local(const fs::path& path, bool writable = false) {
    if (!path.is_absolute() || path.root_name().native().size() != 2 ||
        path.native().find(L'\0') != std::wstring::npos ||
        GetDriveTypeW(path.root_path().c_str()) != DRIVE_FIXED) return false;
    auto current = path.root_path();
    for (const auto& piece : path.relative_path()) {
        current /= piece;
        auto attr = GetFileAttributesW(current.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES) {
            auto code = GetLastError();
            return writable && (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND);
        }
        if ((attr & FILE_ATTRIBUTE_REPARSE_POINT) || (writable && !(attr & FILE_ATTRIBUTE_DIRECTORY)))
            return false;
    }
    return true;
}

bool within(const fs::path& directory, const fs::path& path) {
    auto i = path.begin();
    for (const auto& part : directory) {
        if (i == path.end() || _wcsicmp(part.c_str(), i->c_str())) return false;
        ++i;
    }
    return true;
}

std::string invalid(const Layout& type, const fs::path& path) {
    if (!local(path)) return "Choose an existing folder on a local disk without links.";
    if (type.kind == Game::LCS && !unified::isOpenLcsData(path))
        return "Choose a complete OpenLCS data folder.";
    if (type.kind != Game::LCS) {
        auto check = unified::checkData(type.kind, path);
        if (!check.valid) return check.reason;
    }
    if (!local(path / type.script)) return "Chapter script must be a local file.";
    return {};
}

std::wstring field(const JsonObject& obj, const wchar_t* key) {
    std::wstring text(obj.GetNamedString(key));
    if (text.empty() || text.find(L'\0') != text.npos) throw Error("Invalid chapter text");
    return text;
}

void locate(Chapter& chapter, const std::vector<fs::path>& sources, const JsonObject& obj) {
    const auto type = layout(chapter.format);
    std::vector<fs::path> names;
    for (auto item : obj.GetNamedArray(L"folders")) {
        fs::path path(std::wstring{item.GetString()});
        relativeName(path);
        names.push_back(path);
    }
    std::vector<std::wstring> keys{chapter.key};
    if (obj.HasKey(L"previousKey")) {
        auto key = field(obj, L"previousKey");
        checkKey(key);
        keys.push_back(key);
    }
    auto accept = [&](const fs::path& candidate) {
        if (candidate.empty()) return false;
        auto reason = invalid(type, candidate);
        if (reason.empty()) {
            chapter.data = candidate;
            chapter.reason.clear();
            return true;
        }
        if (chapter.reason.empty()) chapter.reason = reason;
        return false;
    };
    // Prefer a user's previous choice over automatic discovery. Read only the
    // path marker, never copy or migrate existing saves or settings.
    for (const auto& source : sources) for (const auto& key : keys) {
        const auto saved = source / "userfiles" / key / "data-root.txt";
        std::error_code ec;
        if (!local(saved) || fs::file_size(saved, ec) > 131072 || ec) continue;
        std::ifstream in(saved);
        std::string line;
        if (!std::getline(in, line)) continue;
        if (line.compare(0, 3, "\xef\xbb\xbf") == 0) line.erase(0, 3);
        try {
            if (accept(fs::u8path(line))) return;
        } catch (const std::system_error&) {}
    }
    for (const auto& key : keys)
        if (accept(unified::discover(type.kind, sources.front(), key.c_str(), names))) return;
    if (chapter.reason.empty()) chapter.reason = "No unique matching data folder found.";
}
} // namespace

Catalog readCatalog(const fs::path& install) try {
    Catalog result;
    result.install = fs::absolute(install).lexically_normal();
    auto file = result.install / "chapters.json";
    if (!local(file) || !fs::is_regular_file(file) || fs::file_size(file) > 65536)
        throw Error("Missing or oversized chapters.json");
    std::ifstream in(file, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), {}};
    if (text.compare(0, 3, "\xef\xbb\xbf") == 0) text.erase(0, 3);
    const auto doc = JsonObject::Parse(winrt::to_hstring(text));
    if (doc.GetNamedNumber(L"version") != 1) throw Error("Unknown chapter catalog version");
    std::vector<fs::path> sources{result.install};
    if (doc.HasKey(L"previous")) for (auto item : doc.GetNamedArray(L"previous")) {
        std::wstring directory(item.GetString());
        component(directory);
        sources.push_back(result.install.parent_path() / directory);
        wchar_t home[32768];
        DWORD n = GetEnvironmentVariableW(L"USERPROFILE", home, ARRAYSIZE(home));
        if (n && n < ARRAYSIZE(home)) sources.push_back(fs::path(home) / "Games" / directory);
    }
    std::set<std::wstring> keys;
    std::set<uint32_t> ids;
    for (auto entry : doc.GetNamedArray(L"chapters")) {
        auto obj = entry.GetObject();
        Chapter chapter{};
        auto id = obj.GetNamedNumber(L"id");
        if (!(id >= 1 && id <= UINT32_MAX && std::floor(id) == id)) throw Error("Invalid chapter ID");
        chapter.id = static_cast<uint32_t>(id);
        chapter.key = field(obj, L"key");
        checkKey(chapter.key);
        if (!keys.insert(chapter.key).second || !ids.insert(chapter.id).second)
            throw Error("Duplicate chapter ID or key");
        chapter.label = field(obj, L"label");
        chapter.format = field(obj, L"format");
        if (obj.HasKey(L"profile")) chapter.profile = field(obj, L"profile");
        chapter.spinRate = static_cast<float>(obj.GetNamedNumber(L"spinRate"));
        if (!std::isfinite(chapter.spinRate)) throw Error("Invalid spin rate");
        if (obj.HasKey(L"manifest")) {
            chapter.manifest = field(obj,L"manifest");
            relativeName(chapter.manifest);
        }
        if (obj.HasKey(L"explore")) {
            auto start = obj.GetNamedObject(L"explore");
            auto settings = doc.GetNamedObject(L"movement");
            auto number = [](const auto& source, const wchar_t* key, double lo, double hi) {
                double v = source.GetNamedNumber(key);
                if (!std::isfinite(v) || v < lo || v > hi) throw Error("Invalid exploration parameter");
                return static_cast<float>(v);
            };
            auto& e = chapter.explore;
            e.x = number(start, L"x", -100000, 100000);
            e.y = number(start, L"y", -100000, 100000);
            e.z = number(start, L"z", -100000, 100000);
            e.yaw = number(start, L"yaw", -360, 360);
            e.speed = number(settings, L"walk", .1, 25);
            e.sprint = number(settings, L"run", e.speed, 50);
            e.eye = number(settings, L"eye", .1, 5);
            e.bodyRadius = number(settings, L"bodyRadius", .1, 2);
            e.bodyHeight = number(settings, L"bodyHeight", e.eye, 6);
            e.stepHeight = number(settings, L"stepHeight", .01, e.bodyHeight);
            e.slope = number(settings, L"slope", 0, 85);
            e.spawnRange = number(settings, L"spawnRange", 0, 100);
            e.radius = number(settings, L"radius", 100, 800);
            e.refresh = number(settings, L"refresh", 1, e.radius/2);
            e.nearby = number(settings, L"nearby", e.refresh, e.radius);
            e.margin = number(settings, L"margin", 0, e.radius);
            e.ambient = number(settings, L"ambient", 0, 2);
            e.fog = number(settings, L"fog", 0, 1);
            e.turn = number(settings, L"turn", 1, 360);
            e.hour = static_cast<unsigned>(number(start, L"hour", 0, 23));
            e.width = static_cast<unsigned>(number(settings, L"width", 640, 7680));
            e.height = static_cast<unsigned>(number(settings, L"height", 360, 4320));
            e.enabled = !chapter.manifest.empty();
        }
        if (obj.HasKey(L"sectorGrid")) {
            auto geometry = obj.GetNamedObject(L"sectorGrid");
            auto fieldNumber = [&](const wchar_t* name) {
                auto value = static_cast<float>(geometry.GetNamedNumber(name));
                if (!std::isfinite(value) || std::abs(value) > 1e9f) throw Error("Invalid grid parameter");
                return value;
            };
            chapter.grid = {fieldNumber(L"left"),fieldNumber(L"bottom"),
                            fieldNumber(L"width"),fieldNumber(L"height")};
            if (chapter.grid.width <= 0 || chapter.grid.height <= 0)
                throw Error("Empty sector grid");
        }
        if (obj.HasKey(L"volumes")) {
            std::set<std::wstring> seen;
            for (auto item : obj.GetNamedArray(L"volumes")) {
                fs::path name(std::wstring{item.GetString()});
                relativeName(name);
                if (_wcsicmp(name.extension().c_str(), L".lvz") ||
                    !seen.insert(name.native()).second || seen.size() > 64)
                    throw Error("Invalid packed world volume");
                chapter.volumes.push_back(name);
            }
        }
        locate(chapter, sources, obj);
        auto& list = chapter.data.empty() ? result.missing : result.available;
        list.push_back(std::move(chapter));
    }
    if (ids.empty()) throw Error("Empty chapter catalog");
    return result;
} catch (const winrt::hresult_error&) {
    throw Error("Invalid chapters.json");
}

fs::path Mount::asset(const fs::path& relative) const {
    relativeName(relative);
    const auto path = data / relative;
    if (!local(path) || !fs::is_regular_file(path)) throw Error("Missing or unsafe chapter asset");
    return path;
}

Mount mount(const Catalog& catalog, const std::wstring& key, const fs::path& explicitData) {
    checkKey(key);
    for (const auto* list : {&catalog.available, &catalog.missing}) for (const auto& c : *list) {
        if (c.key != key) continue;
        Mount m{};
        m.chapter = c;
        m.data = explicitData.empty() ? c.data : explicitData;
        if (m.data.empty()) throw Error(c.reason);
        const auto type = layout(c.format);
        const auto reason = invalid(type, m.data);
        if (!reason.empty()) throw Error(reason);
        m.chapter.data = m.data;
        m.chapter.reason.clear();
        m.script = m.asset(type.script);
        auto users = catalog.install / "userfiles" / key;
        m.saves = users / "saves";
        m.settings = users / "settings";
        if (!local(m.saves, true) || !local(m.settings, true))
            throw Error("Unsafe chapter user directories");
        const auto dataRoot = fs::canonical(m.data);
        const auto userRoot = fs::weakly_canonical(users);
        if (within(dataRoot, userRoot) || within(userRoot, dataRoot))
            throw Error("Keep chapter saves and settings separate from original data");
        return m;
    }
    throw Error("Unknown chapter");
}
} // namespace rnc::chapters
