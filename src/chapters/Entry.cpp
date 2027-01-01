#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "Campaign.h"
#include "Scene.h"

#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {
namespace fs = std::filesystem;
using namespace rnc::chapters;
std::unique_ptr<Campaign> current;
fs::path install() {
    wchar_t file[32768];
    const auto n = GetModuleFileNameW(nullptr, file, ARRAYSIZE(file));
    if (!n || n >= ARRAYSIZE(file)) throw std::runtime_error("Cannot locate chapter catalog");
    return fs::path(file).parent_path();
}
void output(const std::string& line) {
    auto handle = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!handle || handle == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(handle, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
}
void env(const wchar_t* key, const std::wstring& value) {
    if (_wputenv_s(key, value.c_str())) throw std::runtime_error("Cannot set content paths");
}
std::wstring text(const fs::path& root, const wchar_t* key) {
    wchar_t value[1024];
    auto size = GetPrivateProfileStringW(L"chapters", key, L"", value, ARRAYSIZE(value),
                                        (root / "menu.ini").c_str());
    if (!size || size >= ARRAYSIZE(value)-1) throw std::runtime_error("Missing chapter menu text");
    return value;
}
struct Menu {
    std::vector<std::wstring> labels;
    std::vector<TASKDIALOG_BUTTON> buttons;
    std::vector<int> disabled;
    static HRESULT CALLBACK init(HWND window, UINT msg, WPARAM, LPARAM, LONG_PTR ptr) {
        if (msg == TDN_CREATED) {
            for (auto id : reinterpret_cast<Menu*>(ptr)->disabled)
                SendMessageW(window, TDM_ENABLE_BUTTON, id, FALSE);
        }
        return S_OK;
    }
    std::wstring choose(const Catalog& catalog) {
        auto& root = catalog.install;
        labels.reserve(catalog.available.size());
        for (auto& ch : catalog.available) {
            int id = 100 + static_cast<int>(labels.size());
            bool ready = false;
            try {
                auto campaign = Campaign::load(mount(catalog, ch.key));
                ready = campaign.playable();
            } catch (const std::exception& e) { output(e.what() + std::string("\n")); }
            if (!ready) disabled.push_back(id);
            labels.push_back(ch.label + L"\n" + text(root, ready ? L"play" : L"pending"));
            buttons.push_back({id,labels.back().c_str()});
        }
        auto title = text(root,L"title"), heading = text(root,L"heading");
        auto info = text(root,buttons.empty() ? L"missing" : L"description");
        TASKDIALOGCONFIG dlg{sizeof(dlg)};
        dlg.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
        dlg.dwCommonButtons = TDCBF_CLOSE_BUTTON;
        dlg.pszWindowTitle = title.c_str();
        dlg.pszMainInstruction = heading.c_str();
        dlg.pszContent = info.c_str();
        dlg.cButtons = static_cast<UINT>(buttons.size());
        dlg.pButtons = buttons.data();
        dlg.pfCallback = init;
        dlg.lpCallbackData = reinterpret_cast<LONG_PTR>(this);
        int selected = 0;
        if (FAILED(TaskDialogIndirect(&dlg, &selected, nullptr, nullptr)))
            throw std::runtime_error("Cannot open chapter menu");
        if (selected < 100) return {};
        return catalog.available.at(selected-100).key;
    }
};

void inspect(const Campaign& c, bool survey) {
    std::size_t total = c.scripts.main().size();
    for (std::size_t i=0; i<c.scripts.count(); ++i)
        total += c.scripts.mission(i).size();
    const auto& entries = c.archive.entries();
    if (entries.empty()) throw std::runtime_error("Empty content archive");
    std::vector<std::uint8_t> bytes;
    std::string error;
    if (!c.archive.read(entries.front().name, bytes, error) || bytes.empty())
        throw std::runtime_error(error);
    const auto scene = Scene::read(c);
    std::ostringstream s;
    s << fs::path(c.source.chapter.key).u8string() << " mission_scripts=" << c.scripts.count()
      << " script_bytes=" << total << " time_samples=" << c.sky.slots*c.sky.weathers
      << " archive_entries=" << entries.size() << " sample_bytes=" << bytes.size()
      << " world_sectors=" << scene.sectors << " placements=" << scene.objects.size() << " story=" << (c.playable() ? "enabled" : "unsupported") << "\n";
    output(s.str());
    if (survey) output("density=" + scene.density() + "\n");
}
}

int BeginChapter() {
    bool interactive = true;
    try {
        int count = 0;
        const auto args = CommandLineToArgvW(GetCommandLineW(), &count);
        if (!args) return 1;
        std::unique_ptr<void, decltype(&LocalFree)> cleanup(args, LocalFree);
        interactive = count == 1;
        std::wstring key;
        fs::path path;
        bool check = false, survey = false;
        for (int i=1; i<count; ++i) {
            std::wstring arg = args[i];
            if (arg == L"--chapter" && i+1<count && key.empty()) key = args[++i];
            else if (arg == L"--data" && i+1<count && path.empty()) path = args[++i];
            else if (arg == L"--survey") survey = check = true;
            else if (arg == L"--check") check = true;
            else throw std::runtime_error("Expected --chapter KEY [--data PATH] [--check]");
        }
        auto root = install();
        auto catalog = readCatalog(root);
        if (key.empty() && !path.empty()) throw std::runtime_error("Specify a chapter for explicit data");
        if (check && key.empty()) {
            bool ok = !catalog.available.empty();
            for (const auto& ch : catalog.available) {
                try { inspect(Campaign::load(mount(catalog, ch.key)),survey); }
                catch (const std::exception& e) {
                    output(fs::path(ch.key).u8string()+" "+e.what()+"\n");
                    ok = false;
                }
            }
            return ok ? 0 : 1;
        }
        if (interactive) key = Menu{}.choose(catalog);
        if (key.empty()) return interactive ? 0 : 1;
        auto campaign = Campaign::load(mount(catalog, key, path));
        if (check) { inspect(campaign,survey); return 0; }
        if (!campaign.playable()) throw std::runtime_error("This chapter has no compatible world and script interpreter yet");
        auto& source = campaign.source;
        fs::create_directories(source.saves);
        fs::create_directories(source.settings);
        fs::current_path(root);
        env(L"GTA_COLLECTION_ORIGINAL", source.data.native());
        env(L"GTA_COLLECTION_USERFILES", source.saves.native());
        env(L"GTA_COLLECTION_CACHE", L"");
        env(L"RNC_MOD_PROFILE", source.chapter.profile);
        env(L"RNC_CLASSIC_VIEW", L"1");
        current = std::make_unique<Campaign>(std::move(campaign));
        return -1;
    } catch (const std::exception& e) {
        output(std::string(e.what()) + "\n");
        if (interactive) MessageBoxA(nullptr, e.what(), nullptr, MB_OK|MB_ICONERROR);
        return 1;
    }
}

float ChapterWheelRate() { return current->source.chapter.spinRate; }
void ChapterScriptDirectory(unsigned& mainBytes, unsigned& largest, unsigned short& count,
                            int* offsets, unsigned capacity) {
    const auto& s = current->scripts;
    mainBytes = static_cast<unsigned>(s.main().size());
    largest = s.largest();
    count = 0;
    if (s.count() > capacity) return;
    count = static_cast<unsigned short>(s.count());
    for (unsigned i = 0; i < count; ++i) offsets[i] = static_cast<int>(s.offset(i));
}

bool ChapterScriptBytes(int index, void* dest, unsigned capacity) {
    const auto& s = current->scripts;
    if (index < -1 || (index >= 0 && static_cast<unsigned>(index) >= s.count())) return false;
    const auto bytes = index == -1 ? s.main() : s.mission(index);
    if (bytes.size() > capacity) return false;
    std::memcpy(dest, bytes.data(), bytes.size());
    std::memset(static_cast<unsigned char*>(dest) + bytes.size(), 0, capacity - bytes.size());
    return true;
}

const unsigned char* ChapterDirectory(const char* directory, unsigned& count) {
    // Additional texture dictionaries still use the engine's own directories.
    const auto& archive = current->archive;
    if (archive.classicIndex().empty() ||
        _wcsicmp(fs::path(directory).filename().c_str(), L"gta3.dir")) return nullptr;
    count = static_cast<unsigned>(archive.recordCount());
    return archive.classicIndex().data();
}
void ChapterSky(unsigned hour, unsigned weather, int& ar, int& ag, int& ab,
                int& tr, int& tg, int& tb, int& br, int& bg, int& bb) {
    const auto& table = current->sky;
    if (hour >= table.slots || weather >= table.weathers) return;
    const auto& entry = table.timecycle[hour][weather];
    ar = entry.ambient[0]; ag = entry.ambient[1]; ab = entry.ambient[2];
    tr = entry.skyTop[0]; tg = entry.skyTop[1]; tb = entry.skyTop[2];
    br = entry.skyBottom[0]; bg = entry.skyBottom[1]; bb = entry.skyBottom[2];
}

bool ChapterPlacement(const char* line, int& model, float& x, float& y, float& z,
                      float& ax, float& ay, float& az, float& angle) {
    try {
        const auto item = parsePlacement(current->source, line);
        if (item.model > INT_MAX) return false;
        model = static_cast<int>(item.model);
        x = item.position[0]; y = item.position[1]; z = item.position[2];
        ax = item.rotation[0]; ay = item.rotation[1]; az = item.rotation[2]; angle = item.rotation[3];
        return true;
    } catch (const std::exception&) { return false; }
}
