#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../unified/Shelf.h"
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
#include "Explore.h"
#include "ScriptStart.h"
#ifdef RNC_STORY_RUNTIME
#include "core/ModCore.h"
#include "core/Display.h"
#endif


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
bool nativeStory(const Campaign& c) {
#ifdef RNC_STORY_RUNTIME
    const auto& layout=c.source.chapter.format;
    return layout==L"vc-pc" || layout==L"lcs-pc" || layout==L"sa-pc";
#else
    (void)c;
    return false;
#endif
}
std::wstring choose(const Catalog& catalog, fs::path& path) {
    using namespace rnc::unified;
    const auto& root=catalog.install;
    auto ui=readSelector(root/"selector.json");
    ui.unavailable=text(root,L"pending");
    std::vector<Slot> slots;
    auto entries=std::move(ui.titles);
    ui.titles.clear();
    auto probe=[&](const std::wstring& key, const fs::path& folder) {
        auto campaign=Campaign::load(mount(catalog,key,folder));
        const bool story = campaign.playable() || nativeStory(campaign);
        const bool roaming = !story && campaign.source.chapter.explore.enabled;
        return Slot{campaign.source.data,story || roaming,text(root,L"description"),
                    text(root,roaming ? L"explore" : L"play")};
    };
    for (const auto* list : {&catalog.available,&catalog.missing}) for (const auto& ch:*list) {
        auto match=std::find_if(entries.begin(),entries.end(),[&](const Title& t){return t.key==ch.key;});
        Title title{};
        if (match!=entries.end()) title=*match;
        title.key=ch.key;
        title.label=ch.label;
        if (title.instructions.empty()) title.instructions=text(root,L"missing");
        ui.titles.push_back(std::move(title));
        Slot slot{{},false};
        if (!ch.data.empty()) try {slot=probe(ch.key,ch.data);}
        catch (const std::exception& e) {output(e.what()+std::string("\n"));}
        slots.push_back(std::move(slot));
    }
    auto locate=[&](HWND owner,size_t i) {
        auto folder=pickFolder(owner);
        if (folder.empty()) return;
        const auto& key=ui.titles.at(i).key;
        auto slot=probe(key,folder);
        saveFolder(root,key,folder);
        slots.at(i)=std::move(slot);
    };
    auto selection=showShelf(root,ui,slots,{},locate);
    if (!selection) return {};
    path=slots.at(selection->title).data;
    return ui.titles.at(selection->title).key;
}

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
      << " world_sectors=" << scene.sectors << " placements=" << scene.objects.size() << " story=" << ((c.playable() || nativeStory(c)) ? "enabled" : "unsupported") << "\n";
    if (!c.source.chapter.manifest.empty()) {
        const auto start = decodeScriptStart(c.scripts.main(), c.source.chapter.format);
        s << "startup_decoded=" << start.handled << " stop_byte=" << start.stop
          << " next_opcode=" << std::hex << start.opcode << "\n";
    }
    output(s.str());
    if (survey) output("density=" + scene.density() + "\n");
}
}

#ifdef RNC_STORY_RUNTIME
extern "C" int RncStoryBegin(const wchar_t*,const wchar_t*,const wchar_t*,const wchar_t*);
extern "C" unsigned RncStorySize(int index) {
    if (!current) return 0;
    const auto& scripts=current->scripts;
    if (index==-2) return scripts.largest();
    if (index==-1) return static_cast<unsigned>(scripts.main().size());
    if (index<0 || static_cast<unsigned>(index)>=scripts.count()) return 0;
    return static_cast<unsigned>(scripts.mission(index).size());
}
extern "C" void RncStoryEvent(const char* type,int value) {
    if (type) output(std::string("chapter ")+type+" "+std::to_string(value)+"\n");
}
extern "C" int RncStoryRead(int index,void* dest,unsigned capacity) {
    const auto count=RncStorySize(index);
    if (!dest || index < -1 || !count || count>capacity || count>INT_MAX) return -1;
    auto& scripts=current->scripts;
    const auto bytes=index<0 ? scripts.main() : scripts.mission(index);
    std::memcpy(dest,bytes.data(),bytes.size());
    RncStoryEvent("script_read", index);
    return static_cast<int>(count);
}
#endif

int BeginChapter() {
    bool interactive = true;
    try {
        int count = 0;
        const auto args = CommandLineToArgvW(GetCommandLineW(), &count);
        if (!args) return 1;
        std::unique_ptr<void, decltype(&LocalFree)> cleanup(args, LocalFree);
        interactive = count == 1;
        std::wstring key;
#ifdef RNC_STORY_RUNTIME
        std::wstring profile;
#endif
        fs::path path;
        bool check = false, survey = false, onFoot = false;
        for (int i=1; i<count; ++i) {
            std::wstring arg = args[i];
            if (arg == L"--chapter" && i+1<count && key.empty()) key = args[++i];
#ifdef RNC_STORY_RUNTIME
            else if (arg == L"--profile" && i+1<count && profile.empty() && *args[i+1]) profile = args[++i];
#endif
            else if (arg == L"--data" && i+1<count && path.empty()) path = args[++i];
            else if (arg == L"--explore") onFoot = true;
            else if (arg == L"--survey") survey = check = true;
            else if (arg == L"--check") check = true;
            else throw std::runtime_error("Expected --chapter KEY [--data PATH] [--check]");
        }
        auto root = install();
#ifdef RNC_STORY_RUNTIME
        if (!check) RncDisplayLoad((root/L"display.ini").c_str());
#endif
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
#ifdef RNC_STORY_RUNTIME
        if (!profile.empty() && key.empty() && !onFoot) interactive = true;
#endif
        if (interactive) key = choose(catalog,path);
        if (key.empty()) return interactive ? 0 : 1;
        auto campaign = Campaign::load(mount(catalog, key, path));
        if (check) { inspect(campaign,survey); return 0; }
        if (campaign.source.chapter.explore.enabled && !campaign.playable() &&
            (onFoot || !nativeStory(campaign))) {
            fs::current_path(root);
            return explore(campaign, text(root,L"controls"));
        }
#ifdef RNC_STORY_RUNTIME
        if (nativeStory(campaign)) {
            auto& m=campaign.source;
            fs::create_directories(m.saves);
            fs::create_directories(m.settings);
            const auto resources=root/L"support"/m.chapter.format;
            fs::current_path(m.settings);
            current=std::make_unique<Campaign>(std::move(campaign));
            const auto& data=current->source;
            startMods(root,data.chapter.id,data.data,data.settings,profile);
            const int result=RncStoryBegin(data.chapter.format.c_str(), data.data.c_str(),
                                 resources.c_str(),data.saves.c_str());
            RncModStop();
            return result;
        }
#endif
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
#ifdef RNC_STORY_RUNTIME
        startMods(root,source.chapter.id,source.data,source.settings,profile);
#endif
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
#ifdef RNC_STORY_RUNTIME
    int copied=RncStoryRead(index,dest,capacity);
    if (copied<=0) return false;
    std::memset(static_cast<unsigned char*>(dest)+copied, 0, capacity-copied);
#else
    const auto& s = current->scripts;
    if (index < -1 || (index >= 0 && static_cast<unsigned>(index) >= s.count())) return false;
    const auto bytes = index == -1 ? s.main() : s.mission(index);
    if (bytes.size() > capacity) return false;
    std::memcpy(dest, bytes.data(), bytes.size());
    std::memset(static_cast<unsigned char*>(dest) + bytes.size(), 0, capacity - bytes.size());
#endif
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
