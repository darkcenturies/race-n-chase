#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <set>
#include <vector>
#include "GameData.h"

#pragma comment(lib, "advapi32")
#pragma comment(lib, "windowsapp")
namespace fs = std::filesystem;
namespace rnc::unified {
namespace {
fs::path envPath(const wchar_t* name) {
    wchar_t text[32768];
    const auto n = GetEnvironmentVariableW(name, text, ARRAYSIZE(text));
    return n && n < ARRAYSIZE(text) ? fs::path(text) : fs::path();
}
bool local(const fs::path& path) {
    if (!path.is_absolute() || path.root_name().native().size() != 2 ||
        GetDriveTypeW(path.root_path().c_str()) != DRIVE_FIXED) return false;
    for (auto p = path; p.has_relative_path(); p = p.parent_path()) {
        auto attr = GetFileAttributesW(p.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    }
    return true;
}
std::vector<fs::path> packages(const fs::path& host) {
    std::vector<fs::path> result{host, host.parent_path() / "Race-n-Chase",
                                 envPath(L"USERPROFILE") / "Games/Race-n-Chase"};
    const auto file = envPath(L"LOCALAPPDATA") / "Race-n-Chase/Updater/settings.json";
    std::error_code ec;
    if (!local(file) || fs::file_size(file, ec) > 65536 || ec) return result;
    try {
        // The updater records package roots. Use them only to find the Game
        // section of race-n-chase.ini. Never load code from its history.
        std::ifstream in(file, std::ios::binary);
        std::string text{std::istreambuf_iterator<char>(in), {}};
        if (text.compare(0, 3, "\xef\xbb\xbf") == 0) text.erase(0, 3);
        auto entries = winrt::Windows::Data::Json::JsonArray::Parse(winrt::to_hstring(text));
        for (auto entry : entries) {
            if (result.size() >= 35) break;
            auto folder = entry.GetObject().GetNamedString(L"Folder", L"");
            if (!folder.empty()) result.emplace_back(folder.c_str());
        }
    } catch (const winrt::hresult_error&) {} // stale or malformed optional preferences
    return result;
}
void libraries(std::vector<fs::path>& bases, const fs::path& steam) {
    if (!local(steam)) return;
    bases.push_back(steam / "steamapps/common");
    auto file = steam / "steamapps/libraryfolders.vdf";
    if (!local(file)) return;
    std::ifstream in(file);
    std::string line, key, value;
    for (unsigned n = 0; n < 8192 && std::getline(in, line); ++n) {
        std::istringstream fields(line);
        if (fields >> std::quoted(key) >> std::quoted(value) && key == "path") {
            try { bases.push_back(fs::u8path(value) / "steamapps/common"); }
            catch (const std::system_error&) {}
        }
    }
}
}
fs::path discover(Game g, const fs::path& host, const wchar_t* key) {
    auto valid = [g](const fs::path& p) {
        return local(p) && checkData(g, p).valid;
    };
    const auto saved = host / "userfiles" / key / "data-root.txt";
    if (local(saved)) {
        std::string line;
        std::ifstream in(saved);
        if (std::getline(in, line)) {
            try {
                auto p = fs::u8path(line);
                if (valid(p)) return p;
            } catch (const std::system_error&) {}
        }
    }
    if (g == Game::III) {
        for (auto& package : packages(host)) {
            auto ini = package / "race-n-chase.ini";
            if (!local(ini)) continue;
            wchar_t path[32768]{};
            GetPrivateProfileStringW(L"Game", L"DataPath", L"", path, ARRAYSIZE(path), ini.c_str());
            fs::path p(path);
            if (!p.is_absolute()) continue;
            if (!_wcsicmp(p.extension().c_str(), L".exe")) p = p.parent_path();
            if (valid(p)) return p;
        }
    }
    std::vector<fs::path> bases{host.parent_path(), envPath(L"USERPROFILE") / "Games"};
    wchar_t dir[32768];
    DWORD size = sizeof(dir);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath",
                     RRF_RT_REG_SZ, nullptr, dir, &size) == ERROR_SUCCESS)
        libraries(bases, dir);
    libraries(bases, envPath(L"ProgramFiles(x86)") / "Steam");
    std::vector<const wchar_t*> names;
    switch (g) {
    case Game::III: names = {L"Grand Theft Auto 3", L"gta3pcdata", L"gta3pc", L"gta3", L"re3"}; break;
    case Game::VC: names = {L"Grand Theft Auto Vice City", L"gta-vc", L"reVC"}; break;
    case Game::SA: names = {L"Grand Theft Auto San Andreas", L"gta_sa", L"reSA"}; break;
    case Game::LCS: names = {L"OpenLCS", L"reLCS/data", L"reLCS", L"Liberty City Stories"}; break;
    case Game::VCS: names = {L"reVCS/data", L"reVCS", L"Vice City Stories"}; break;
    }
    std::set<fs::path> checked;
    fs::path match;
    for (const auto& base : bases) for (auto leaf : names) {
        auto p = base / leaf;
        if (!checked.insert(p).second || !valid(p)) continue;
        if (!match.empty() && !fs::equivalent(match, p)) return {};
        match = p;
    }
    return match;
}
} // namespace rnc::unified
