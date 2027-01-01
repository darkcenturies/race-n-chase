#include "common.h"
#ifdef COLLECTION_EXTERNAL_TRAINER
bool CollectionTrainerToggle(bool);
bool CollectionTrainerMatches(bool);
#endif
#include "CollectionModMenu.h"
extern bool ScenerySetting(int);
#ifdef INTEGRATED_BETA
#include "VehicleDynamics.h"
#ifndef COLLECTION_MENU_VICE
#include "ModGroups.h"
#endif
#endif
#include "Frontend.h"
#include "frontendoption.h"
#include "Font.h"
#include "CollectionFeatures.h"
#include "VehicleModelInfo.h"
#ifndef COLLECTION_MENU_VICE
#include "WeaponInfo.h"
#include "PauseBackdrop.h"
#endif
#include "StoryLoadingSwitch.h"
extern bool CollectionSetGenericGeometry(const char* mesh,const char* textures);
#include "TxdStore.h"
#include "RwHelper.h"
#ifndef COLLECTION_MENU_VICE
#include "Particle.h"
#endif
#if !defined(COLLECTION_MENU_VICE) && __has_include("RadioHost.h")
#include "AppearanceHost.h"
#include "PlayerPed.h"
#include "World.h"
#include "PlayerInfo.h"
#include "PlayerSkin.h"
#include "RadioHost.h"
#include "HudHost.h"
#include "MenuHost.h"
#include "IndustryHost.h"
extern const char* CollectionPlacementProvider();
extern bool CollectionPortlandProps(bool enabled);
#include "FireHost.h"
extern void CollectionReloadParticleTextures();
#include "FirstPersonClient.h"
#include "VehicleShapeHost.h"
#include "VehicleShapeService.h"
#include "DialogueHost.h"
#include "BuskerHost.h"
#include "TrainerHost.h"
#include "TimecycleChoice.h"
#include "CollectionControllerArt.h"
#include "CollectionLanguage.h"
#include "FontHost.h"
#ifdef AUDIO_OAL
#include "sampman.h"
#endif
extern bool CollectionSetVehicleModels(bool enabled);
extern bool CollectionSetPedestrianModels(bool enabled);
#define COLLECTION_RADIO_SWITCHES
#endif
#include "Sprite2d.h"
#include "Pad.h"
#include "Timer.h"
#include "Timecycle.h"
#include "HandlingMgr.h"
#include "main.h"
#include "Text.h"
#include "ModLoaderMenu.h"
#include "SettingsService.h"
#include "ModListScroll.h"
#include "CollectionProfile.h"
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>

#if defined(RW_D3D9) && (defined(COLLECTION_MENU_VICE) || defined(COLLECTION_RADIO_SWITCHES))
#if !defined(COLLECTION_MENU_VICE) && defined(GRAPHICS_MENU_OPTIONS)
#include "Re3ModApi.h"
#include "PixelService.h"
#include "CollectionShadows.h"
#include <utility>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
#define COLLECTION_PIXEL_OPTIONS
#endif
#define COLLECTION_PIXEL_SWITCH
extern bool CollectionPixelToggle(bool enabled);
#ifndef COLLECTION_MENU_VICE
extern bool CollectionBetaAoSupported();
extern bool CollectionPixelMatches(bool enabled);
#endif
#endif

#if defined(COLLECTION_MENU_VICE) && __has_include("WorldRadar.h")
#include "WorldRadar.h"
#include "World.h"
#include "PlayerInfo.h"
#include "WorldUi.h"
#define COLLECTION_FOREVER_SWITCHES
#endif
#ifndef COLLECTION_MENU_VICE
#include "ModelInfo.h"
#include "Ped.h"
#include "VehicleModelInfo.h"
#include "PedType.h"
#include "Population.h"
#endif

extern bool CollectionReloadFonts(const char* filename, bool campaignFonts, bool enabled, bool alphaFonts);
extern bool CollectionReloadHud(const char* filename, bool foreverColours);

#ifndef COLLECTION_MENU_VICE
// The GTA III frontend atlas uses uppercase slots for its upright lettering.
// Keep the original label intact for mod lookup, search and restart indicators.
wchar* CollectionModMenu::NativeCaption(const char* key, wchar* text, bool rightColumn)
{
    if (!rightColumn && key && !std::strcmp(key, "FET_GFX") && PauseBackdrop::Visible() &&
        CMenuManager::m_PrefsLanguage == CMenuManager::LANGUAGE_AMERICAN) {
        static wchar graphics[] = {'G','R','A','P','H','I','C','S',' ','S','E','T','U','P',0};
        return graphics;
    }
    if (!text || !key || (std::strncmp(key, "ML_", 3) != 0 && std::strcmp(key, "FEC_FPC") != 0)) return text;
    static std::basic_string<wchar> columns[2];
    auto& caption = columns[rightColumn];
    caption.assign(text);
    if (!std::strcmp(key, "ML_FYHH"))
        std::replace(caption.begin(), caption.end(), wchar('/'), wchar('-'));
    bool token = false;
    for (auto& ch : caption) {
        if (ch == '~') token = !token;
        else if (!token) ch = TheText.GetUpperCase(ch);
    }
    return caption.data();
}
#endif

#ifdef INTEGRATED_BETA
#include "RncPlugin.h"
#include "GameDataPath.h"
static bool RequiresDepthTexture(const std::string& id)
{
#ifndef RNC_UNIFIED
    if (id == ModData::NativeOwner("ProjectedShadows")) return true;
#endif
    return id == CollectionFeatures::FeatureOwner("BetaAmbientOcclusion");
}
static bool BetaSimpleSwitch(const std::string& id)
{
#ifdef RNC_UNIFIED
    if (id == ModData::NativeOwner("ProjectedShadows")) return false;
#endif
    for (const auto& r : ModData::Rows("groups"))
        if (r.size()==2 && r[0]=="direct" && r[1]==id) return true;
    for (const auto& r : ModData::Rows("resources"))
        if (r.size()==3 && r[0]=="menu-provider" && r[2]==id) return true;
    return false;
}
#include "BetaLive.inc"
#endif
#ifdef CUSTOM_FRONTEND_OPTIONS
namespace {
const ModMenu::Api* LoadMenu()
{
    // The integrated host keeps the menu tables inside the executable.
    const auto* api = GetModLoaderMenu(ModMenu::version);
    return api && api->size == sizeof(ModMenu::Api) ? api : nullptr;
}
const ModMenu::Api* menuApi;
std::vector<ModMenu::Item> entries;
const char* ModKey(int slot) { return menuApi->key(slot); }

re3mod::CollectionProfile profile;
auto& mods = profile.mods;
int firstMod, selectedMod;
std::string modSearch;
#ifdef COLLECTION_MENU_VICE
constexpr int visibleMods = 8, pages = 1;
#else
constexpr int visibleMods = 16, pages = 0;
static_assert(visibleMods + 1 < NUM_MENUROWS, "Reserve Back and a terminating row");
#endif
std::vector<int> listOrder;
int ModRows() { return std::min(int(listOrder.size()), visibleMods); }
int LastTop() { return int(listOrder.size()) - ModRows(); }
int ModOffset(int requested) { return std::clamp(requested, 0, LastTop()); }
int configuration = MENUPAGE_NONE, modifications = MENUPAGE_NONE, detail = MENUPAGE_NONE;

// Keep the launcher's alphabetical catalog intact. Only the displayed rows move.
int onCount, waitingCount;
int CatalogIndex(int row) { return listOrder[row]; }

#if defined(INTEGRATED_BETA) && !defined(COLLECTION_MENU_VICE)
#define RNC_BETA_PACKS
namespace BetaPacks {
constexpr int screen = MENUPAGE_UNK + 9;
static_assert(screen < MENUPAGES, "Reserve the pack page after Extras");
ModGroups::Catalog catalog;
const char* const keys[] = {"ML_PK0","ML_PK1","ML_PK2","ML_PK3","ML_PK4","ML_PK5",
                            "ML_PK6","ML_PK7","ML_PK8","ML_PK9","ML_PKA"};
static_assert(sizeof(keys) / sizeof(*keys) == ModGroups::Capacity, "Menu capacity mismatch");
std::vector<int> groups, fullOrder;
std::vector<const char*> labels;
bool active;
int section = -1, returnRow;
CMenuScreenCustom completeList;

void Prepare()
{
    if (GetNumberOfMenuOptions(screen)) return;
    catalog = ModGroups::Parse(ModText::Read("GTA_COLLECTION_MOD_GROUPS", 65536));
    if (catalog.custom < 0) return; // Missing or malformed data uses the flat menu.
    for (const auto& m : mods) {
        const auto it = catalog.members.find(m.id);
        const bool known = it != catalog.members.end();
        groups.push_back(known ? it->second.group : catalog.custom);
        labels.push_back(known ? it->second.label.c_str() : nullptr);
        active |= known;
    }
}

void Filter()
{
    fullOrder = listOrder;
    if (section < 0) return;
    listOrder.erase(std::remove_if(listOrder.begin(),listOrder.end(),
        [](int i){ return groups[i] != section; }),listOrder.end());
    onCount = waitingCount = 0;
    for (int i : listOrder) if (entries[i].enabled) {
        if (entries[i].waiting) ++waitingCount;
        else ++onCount;
    }
}
}
#endif

const char* MenuName(int i)
{
#ifdef RNC_BETA_PACKS
    if (BetaPacks::active && BetaPacks::labels[i]) return BetaPacks::labels[i];
#endif
    return mods[i].name.c_str();
}

int SelectedListRow()
{
    return int(std::find(listOrder.begin(), listOrder.end(), selectedMod) - listOrder.begin());
}

void OrderModList()
{
    const int slot = SelectedListRow() - firstMod;
    entries.clear();
    for (const auto& mod : mods)
        entries.push_back({mod.id.c_str(), MenuName(int(entries.size())), mod.enabled, mod.enabled && profile.Missing(mod)});
    listOrder.resize(entries.size());
    menuApi->order(entries.data(), int(entries.size()), listOrder.data(), &onCount, &waitingCount);
#ifdef RNC_BETA_PACKS
    if (BetaPacks::active) BetaPacks::Filter();
#endif
    if (detail != MENUPAGE_NONE && FrontEndMenuManager.m_nCurrScreen == detail)
        firstMod = ModOffset(SelectedListRow() - slot);
}

wchar* Widen(const std::string& value, wchar (&buffer)[128])
{
    size_t i = 0;
    for (; i < value.size() && i < 127; ++i)
        buffer[i] = static_cast<unsigned char>(value[i]);
    buffer[i] = 0;
    return buffer;
}

template<class Fn> Fn LoaderFunction(const char* name)
{
#ifdef _WIN32
    const auto loader = GetModuleHandleW(L"modloader.asi");
    return loader ? reinterpret_cast<Fn>(GetProcAddress(loader, name)) : nullptr;
#else
    return nullptr;
#endif
}

template<unsigned Id> wchar* DrawConfig(bool* disabled, bool)
{
    const auto get = LoaderFunction<int(*)(unsigned)>("Re3ModMenuConfig");
    const int value = get ? get(Id) : -1;
    *disabled = (value < 0 || Id == 1);
    if (value < 0) return nullptr;
    if (Id != 4) return TheText.Get(value ? "FEM_ON" : "FEM_OFF");
    static wchar text[128];
    return Widen(std::to_string(value) + " MB", text);
}

template<unsigned Id> void SetConfig(int8 action)
{
    if (action == FEOPTION_ACTION_FOCUSLOSS || Id == 1) return;
    const auto get = LoaderFunction<int(*)(unsigned)>("Re3ModMenuConfig");
    const auto set = LoaderFunction<int(*)(unsigned,int)>("Re3ModMenuSetConfig");
    if (!get || !set) return;
    const int value = get(Id);
    if (value >= 0) set(Id, Id == 4 ? std::clamp(value + (action == FEOPTION_ACTION_LEFT ? -1 : 1), 1, 100) : !value);
}

void Refresh(int8 action)
{
    const auto refresh = LoaderFunction<void(*)()>("Re3ModMenuRefresh");
    if (action == FEOPTION_ACTION_SELECT && refresh) refresh();
}

void OpenDetail(int index)
{
    selectedMod = index;
#ifdef COLLECTION_MENU_VICE
    FrontEndMenuManager.SwitchToNewScreen(detail);
#else
    ChangeScreen(detail);
    // The dynamic action bypasses Frontend.cpp's SETUP_SCROLLING.
    FrontEndMenuManager.m_nTotalListRow = 0;
#endif
}

template<int Slot> void SelectMod(int8 action)
{
    if (action == FEOPTION_ACTION_SELECT) OpenDetail(CatalogIndex(firstMod + Slot));
}
template<int Slot> wchar* DrawMod(bool*, bool)
{
    const auto& mod = mods[CatalogIndex(firstMod + Slot)];
    static wchar waiting[128];
    if (mod.enabled && profile.Missing(mod)) return Widen(ModData::Caption("waiting"), waiting);
    return TheText.Get(mod.enabled ? "FEM_ON" : "FEM_OFF");
}
wchar* DrawEnabled(bool*, bool) { return TheText.Get(mods[selectedMod].enabled ? "FEM_ON" : "FEM_OFF"); }
static wchar* DrawPriority(bool*, bool)
{
    static wchar text[128];
    return Widen(std::to_string(mods[selectedMod].priority), text);
}
// Keep the native player model alive while its pack is disabled. The next
// model selection or scene request resolves against the new set of files.
struct AppearanceSwitches {
    std::map<std::filesystem::path, std::string> owners;
    std::map<std::string, bool> enabled;
    AppearanceSwitches() {
        const wchar_t* root = _wgetenv(L"GTA_COLLECTION_MOD_MENU");
        if (!root || !*root) return;
        std::ifstream input(std::filesystem::path(root) / "collection-appearance.txt");
        std::string line;
        while (std::getline(input, line)) {
            std::istringstream row(line);
            std::string id, state, relative;
            if (!std::getline(row, id, '\t') || !std::getline(row, state, '\t') || !std::getline(row, relative)) continue;
            owners.emplace((std::filesystem::path(root) / std::filesystem::u8path(relative)).lexically_normal(), id);
            enabled[id] = state == "1";
        }
    }
};
AppearanceSwitches& SkinSwitches()
{
    static AppearanceSwitches switches;
    return switches;
}

#ifdef COLLECTION_MENU_VICE
struct BitmapLayer { std::string id,file; };
struct BitmapPacks {
    std::map<std::string,std::vector<BitmapLayer>> layers;
    std::map<std::string,bool> enabled;
    static std::string Key(std::string key){
        std::transform(key.begin(),key.end(),key.begin(),[](unsigned char c){ return c=='\\' ? '/' : char(std::tolower(c)); });
        return key;
    }
    BitmapPacks(){
        const wchar_t* root=_wgetenv(L"GTA_COLLECTION_MOD_MENU");
        if(!root || !*root)return;
        std::ifstream input(std::filesystem::path(root)/"collection-skins.txt");
        std::string line;
        while(std::getline(input,line)){
            std::istringstream row(line);
            std::string id,state,key;
            if(!std::getline(row,id,'\t') || !std::getline(row,state,'\t') || !std::getline(row,key))continue;
            auto& layersForKey=layers[Key(key)];
            const auto directory=std::filesystem::path(root)/"collection-live";
            if(layersForKey.empty()){
                const auto base=directory/"base-skins"/key;
                layersForKey.push_back({"",std::filesystem::is_regular_file(base) ? base.u8string() : ""});
            }
            layersForKey.push_back({id,(directory/id/key).u8string()});
            enabled[id]=state=="1";
        }
    }
};
BitmapPacks& SkinBitmaps(){static BitmapPacks packs;return packs;}
#endif

#ifndef COLLECTION_MENU_VICE
struct StreamPacks {
    std::map<std::string,std::pair<std::string,std::string>> files;
    std::map<std::string,bool> enabled;
    StreamPacks(){
        const wchar_t* root=_wgetenv(L"GTA_COLLECTION_MOD_MENU");
        if(!root || !*root)return;
        std::ifstream input(std::filesystem::path(root)/"collection-streams.txt");
        std::string line;
        while(std::getline(input,line)){
            std::istringstream row(line);
            std::string id,state,name;
            if(!std::getline(row,id,'\t') || !std::getline(row,state,'\t') || !std::getline(row,name))continue;
            const auto file=(std::filesystem::path(root)/"collection-live"/id/name).u8string();
            std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return char(std::tolower(c));});
            files.emplace(name,std::make_pair(id,file));
            enabled[id]=state=="1";
        }
    }
};
StreamPacks& StreamedModels(){static StreamPacks packs;return packs;}
#endif

#if defined(RW_D3D9)
struct ParticleTextureChange {
    RwTexture* resident;
    RwTexture* incoming;
};

struct ParticleReload {
    RwTexDictionary* resident;
    std::vector<ParticleTextureChange> changes;
    bool valid = true;
};

bool SwappableParticleRaster(RwRaster* raster)
{
    if (!raster || (raster->platform != rw::PLATFORM_D3D9 && raster->platform != rw::PLATFORM_D3D8) || raster->type != rw::Raster::TEXTURE ||
        raster->parent != raster || raster->privateFlags || raster->pixels || raster->palette) return false;
    auto* native = GETD3DRASTEREXT(raster);
    return native->texture && !native->lockedSurf;
}

RwTexture* MatchParticleTexture(RwTexture* incoming, void* context)
{
    auto& reload = *static_cast<ParticleReload*>(context);
    auto* resident = RwTexDictionaryFindNamedTexture(reload.resident,RwTextureGetName(incoming));
    if ((resident && !SwappableParticleRaster(resident->raster)) || !SwappableParticleRaster(incoming->raster)) {
        reload.valid = false;
        return nullptr;
    }
    reload.changes.push_back({resident,incoming});
    return incoming;
}

bool ReloadParticleDictionary(const std::filesystem::path& path)
{
    const int slot = CTxdStore::FindTxdSlot("particle");
    if (slot < 0 || !CTxdStore::GetSlot(slot)->texDict) return false;
    auto* stream = RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,path.u8string().c_str());
    if (!stream) return false;
    auto* next = RwStreamFindChunk(stream,rwID_TEXDICTIONARY,nil,nil) ? RwTexDictionaryGtaStreamRead(stream) : nullptr;
    RwStreamClose(stream,nil);
    if (!next) return false;
    ParticleReload reload{CTxdStore::GetSlot(slot)->texDict};
    RwTexDictionaryForAllTextures(next,MatchParticleTexture,&reload);
    if (reload.valid && !reload.changes.empty()) {
        // Clouds, coronas and particles cache pointers to the same raster. Keep
        // its address and exchange the managed DX9 texture, palette and format.
        for (int stage=0; stage<8; ++stage) rw::d3d::setTexture(stage,nullptr);
        for (const auto& entry : reload.changes) {
            if (!entry.resident) {
                RwTexDictionaryAddTexture(reload.resident,entry.incoming);
                continue;
            }
            auto* old = entry.resident->raster;
            auto* fresh = entry.incoming->raster;
            std::swap(*GETD3DRASTEREXT(old),*GETD3DRASTEREXT(fresh));
            std::swap(old->format,fresh->format);
            std::swap(old->flags,fresh->flags);
            std::swap(old->platform,fresh->platform);
            std::swap(old->stride,fresh->stride);
            std::swap(old->originalWidth,fresh->originalWidth);
            std::swap(old->originalHeight,fresh->originalHeight);
            std::swap(old->originalStride,fresh->originalStride);
            std::swap(old->width,fresh->width);
            std::swap(old->height,fresh->height);
            std::swap(old->depth,fresh->depth);
            std::swap(entry.resident->filterAddressing,entry.incoming->filterAddressing);
        }
    }
    RwTexDictionaryDestroy(next);
    return reload.valid && !reload.changes.empty();
}
#endif

#ifndef COLLECTION_MENU_VICE
void ReloadCarColours()
{
    CVehicleModelInfo::DeleteVehicleColourTextures();
    // A shorter palette must also restore its unused slots to their startup colours.
    std::fill(std::begin(CVehicleModelInfo::ms_vehicleColourTable),
              std::end(CVehicleModelInfo::ms_vehicleColourTable), RwRGBA{});
    for (int i = 0; i < MODELINFOSIZE; ++i) {
        auto* model = CModelInfo::GetModelInfo(i);
        if (!model || model->GetModelType() != MITYPE_VEHICLE) continue;
        auto* vehicle = static_cast<CVehicleModelInfo*>(model);
        vehicle->m_numColours = 0;
        vehicle->m_currentColour1 = vehicle->m_currentColour2 = 255;
    }
    CVehicleModelInfo::LoadVehicleColours();
}
#endif

#ifdef COLLECTION_RADIO_SWITCHES
bool ApplyWorldTable(const re3mod::CollectionMod& mod)
{
    const auto root = std::filesystem::path(profile.root);
    const auto dir = root / "collection-live" / mod.id;
    if (ModData::MenuOwner("base-provider").empty()) return false;
    const auto data = root / "modloader" / ModData::MenuOwner("base-provider") / "shared/data";
    const std::string variant = mod.enabled ? "on-" : "off-";
    const bool weather = mod.id == ModData::MenuOwner("world-weather") || mod.id == ModData::MenuOwner("early-weather");
    const std::vector<std::string> names = weather ? std::vector<std::string>{"timecyc.dat"} :
        std::vector<std::string>{"handling.cfg", "carcols.dat"};
    // Keep both vehicle tables together if Windows refuses either replacement.
    size_t replaced = 0;
    for (const auto& name : names) {
        const auto temporary = dir / (name + ".new");
        const auto previous = dir / (name + ".previous");
        if (!CopyFileW((dir / (variant + name)).c_str(), temporary.c_str(), FALSE) ||
            !ReplaceFileW((data / name).c_str(), temporary.c_str(), previous.c_str(), 0, nullptr, nullptr)) {
            DeleteFileW(temporary.c_str());
            while (replaced > 0) {
                const auto& prior = names[--replaced];
                MoveFileExW((dir / (prior + ".previous")).c_str(), (data / prior).c_str(), MOVEFILE_REPLACE_EXISTING);
            }
            return false;
        }
        ++replaced;
    }
    for (const auto& name : names) DeleteFileW((dir / (name + ".previous")).c_str());
    if (!FrontEndMenuManager.m_bGameNotLoaded) {
        if (weather) {
            CTimeCycle::Initialise();
            CTimeCycle::Update();
        } else {
            mod_HandlingManager.LoadHandlingData();
            ReloadCarColours();
        }
    }
    return true;
}
#endif

#ifndef COLLECTION_MENU_VICE
struct MenuResources {
    std::string provider, row, on, off;
    struct Sprite { int sprite; const char* texture; };
    Sprite art[4]{};
    bool valid = false;
};

const MenuResources& MenuData()
{
    static const auto data = [] {
        MenuResources out;
        const int slots[] = {MENUSPRITE_FINDGAME, MENUSPRITE_MAINMENU, MENUSPRITE_PLAYERSET, MENUSPRITE_SINGLEPLAYER};
        const auto token = [](const std::string& value) {
            return !value.empty() && value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string::npos;
        };
        for (const auto& r : ModData::Rows("resources")) {
            if (r.size() == 3 && r[0] == "menu-provider" && token(r[1]) && token(r[2]) && out.provider.empty()) {
                out.provider = r[1];
#ifdef INTEGRATED_BETA
                out.row = r[2];
#else
                out.row = out.provider;
#endif
                const auto folder = "collection-live/" + out.provider;
                out.on = folder + "/on";
                out.off = folder + "/off";
            }
            if (r.size() == 5 && r[0] == "menu-art") {
                for (int i = 0; i < 4; ++i) {
                    if (!token(r[i+1]) || r[i+1].size() >= 32) return MenuResources{};
                    out.art[i] = {slots[i], r[i+1].c_str()};
                }
            }
        }
        out.valid = !out.provider.empty() && out.art[0].texture;
        return out;
    }();
    return data;
}

const char* BetaMenuVariant(bool on)
{
    return (on ? MenuData().on : MenuData().off).c_str();
}

bool ReloadBetaMenu(bool enabled)
{
    if (!MenuData().valid) return false;
    const auto& betaMenuArt = MenuData().art;
    const char* file = BetaMenuVariant(enabled);
    auto* stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, file);
    if (!stream) return false;
    auto* atlas = RwStreamFindChunk(stream, rwID_TEXDICTIONARY, nil, nil)
        ? RwTexDictionaryGtaStreamRead(stream) : nil;
    RwStreamClose(stream, nil);
    if (!atlas) return false;
    for (const auto& item : betaMenuArt) {
        if (!RwTexDictionaryFindNamedTexture(atlas, item.texture)) {
            RwTexDictionaryDestroy(atlas);
            return false;
        }
    }
    // Keep the frontend cursor, radio mode and unrelated sprites untouched.
    // Acquire all four references before releasing any previous sprite.
    if (FrontEndMenuManager.m_bSpritesLoaded) {
        CSprite2d ready[ARRAY_SIZE(betaMenuArt)];
        auto* current = RwTexDictionaryGetCurrent();
        RwTexDictionarySetCurrent(atlas);
        for (int i = 0; i < ARRAY_SIZE(betaMenuArt); ++i) {
            ready[i].SetTexture(betaMenuArt[i].texture, "");
            ready[i].SetAddressing(rwTEXTUREADDRESSBORDER);
        }
        RwTexDictionarySetCurrent(current);
        for (const auto& sprite : ready) {
            if (!sprite.m_pTexture) { RwTexDictionaryDestroy(atlas); return false; }
        }
        for (int i = 0; i < ARRAY_SIZE(betaMenuArt); ++i)
            std::swap(ready[i].m_pTexture, FrontEndMenuManager.m_aMenuSprites[betaMenuArt[i].sprite].m_pTexture);
    }
    RwTexDictionaryDestroy(atlas);
    CollectionFeatures::BetaMenuFile() = file;
    return true;
}

bool ReloadBetaHandling(bool enabled)
{
    const char* chosen = ModData::LivePath("handling-hook", enabled ? "on" : "off");
    if (!chosen) return false;
    if (!std::filesystem::is_regular_file(std::filesystem::path(profile.root) / chosen)) return false;
    auto& file = CollectionFeatures::BetaHandlingFile();
    const char* previous = file;
    file = chosen;
    if (!FrontEndMenuManager.m_bGameNotLoaded) mod_HandlingManager.LoadHandlingData();
    if (file) return true;
    file = previous;
    return false;
}

bool InterfaceParts(bool& weapons, bool& pager)
{
    if (ModData::MenuOwner("interface").empty()) return false;
    const auto root = std::filesystem::path(profile.root) / "collection-live" / ModData::MenuOwner("interface");
    std::ifstream input(root / "parts");
    char icons, glyphs;
    if (!(input >> icons >> glyphs) || (icons != '0' && icons != '1') || (glyphs != '0' && glyphs != '1')) return false;
    weapons = icons == '1';
    pager = glyphs == '1';
    return true;
}

bool ApplyBetaInterface(const re3mod::CollectionMod& mod)
{
    bool weapons, pager;
    if (!InterfaceParts(weapons, pager)) return false;
    const auto root = std::filesystem::path(profile.root) / "collection-live" / ModData::MenuOwner("interface");
    const auto target = root / (mod.enabled ? "on" : "off") / "models";
    const auto previous = root / (mod.applied ? "on" : "off") / "models";
    auto fonts = [](const std::filesystem::path& models) {
        return CollectionReloadFonts((models / "fonts.txd").u8string().c_str(), false, false, false);
    };
    if (pager && !fonts(target)) return false;
    auto hud=target/"hud.txd";
#ifdef INTEGRATED_BETA
    if(betaHudOverride)hud=std::filesystem::path(profile.root)/"collection-live/beta-options"/
        (mod.enabled?"on":"off")/"models/hud.txd";
#endif
    if (!CollectionReloadHud(hud.u8string().c_str(), false)) {
        if (pager) fonts(previous);
        return false;
    }
    CollectionFeatures::BetaWeaponHud() = mod.enabled && weapons;
    CollectionFeatures::BetaPager() = mod.enabled && pager;
    return true;
}
#endif

// The profile selects a reader. Only the adapter chooses writable destinations.
std::string ResourceAction(const char* type, const std::string& id)
{
    for (const auto& row : ModData::Rows("resources"))
        if (row.size() == 3 && row[0] == type && row[1] == id) return row[2];
    return {};
}

bool ApplyLiveFile(const re3mod::CollectionMod& mod)
{
#ifdef _WIN32
    const auto& action = ModData::MenuOperation(mod.id);
    const char* target = nullptr;
    if (action == "early-weather" || action == "alternate-weather") target = "data/timecyc.dat";
    else if (action == "hud-bank" || action == "icons" || action == "hud" || action == "hud-alt" || action == "hud-wide") target = "models/hud.txd";
    else if (action == "fonts-alt" || action == "fonts-bank" || action == "fonts") target = "models/fonts.txd";
    else if (action == "menu-alt") target = "models/fronten2.txd";
    else if (action == "car-colours") target = "data/carcols.dat";
    else if (action == "handling") target = "data/handling.cfg";
    else if (action == "demo-loading" && !StoryLoadingSwitch::Screens().demoFile.empty()) target = StoryLoadingSwitch::Screens().demoFile.c_str();
    else if (action == "intro" && !StoryLoadingSwitch::Screens().introFile.empty()) target = StoryLoadingSwitch::Screens().introFile.c_str();
    else return false;
    const auto root = std::filesystem::path(profile.root);
    const auto source = root / "collection-live" / mod.id / (mod.enabled ? "on" : "off");
    if (std::strcmp(target, "models/fonts.txd") == 0) {
        if (!CollectionReloadFonts(source.u8string().c_str(), action == "fonts-bank", mod.enabled, action == "fonts-alt")) return false;
        return true;
    }
    const auto destination = root / target;
    auto temporary = destination;
    temporary += L".collection-tmp";
    // Replace the session directory entry. Never write into a linked donor.
    if (!CopyFileW(source.c_str(), temporary.c_str(), TRUE)) return false;
    if (!MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(temporary.c_str());
        return false;
    }
    if (std::strcmp(target, "models/hud.txd") == 0) {
        if (!CollectionReloadHud(destination.u8string().c_str(), action == "hud-wide" && mod.enabled)) return false;
        if (action == "hud-alt") CollectionFeatures::ViceBetaHud() = mod.enabled;
        if (action == "icons") CollectionFeatures::BetaWeaponHud() = mod.enabled;
#ifdef COLLECTION_RADIO_SWITCHES
        if (action == "hud-bank") {
            if (!mod.enabled) Re3HudRendererRelease();
            CollectionFeatures::GtaHud() = mod.enabled;
        }
#endif
        return true;
    }
#ifndef COLLECTION_MENU_VICE
    if (action == "car-colours") {
        if (FrontEndMenuManager.m_bGameNotLoaded) return true;
        ReloadCarColours();
        return true;
    }
#else
    if (action == "menu-alt") {
        if (FrontEndMenuManager.m_bSpritesLoaded) {
            FrontEndMenuManager.UnloadTextures();
            FrontEndMenuManager.LoadAllTextures();
        }
        return true;
    }
#endif
    if (action == "handling") mod_HandlingManager.LoadHandlingData();
    else if (action == "early-weather" || action == "alternate-weather") CTimeCycle::Initialise();
    else {
        if (action == "demo-loading") CollectionFeatures::BetaLoading() = mod.enabled;
        DestroySplashScreen();
    }
    return true;
#else
    return false;
#endif
}

#ifdef COLLECTION_RADIO_SWITCHES
void RefreshCharacterSelection(bool defaultModelChanged)
{
    if(FrontEndMenuManager.m_bGameNotLoaded)return;
    auto& player=CWorld::Players[CWorld::PlayerInFocus];
    if(!player.m_pPed || !player.m_aSkinName[0])return;
    if(!strcmp(player.m_aSkinName,DEFAULT_SKIN_NAME)){
        if(defaultModelChanged){
            player.LoadPlayerSkin();
            Re3AppearanceSetPlayer(player.m_pPed,DEFAULT_SKIN_NAME);
        }
    }else if(Re3AppearanceBuiltin(player.m_aSkinName) && !Re3AppearanceAvailable(player.m_aSkinName)){
        player.SetPlayerSkin(DEFAULT_SKIN_NAME);
        if(!strcmp(player.m_aSkinName,DEFAULT_SKIN_NAME)){
            strcpy(FrontEndMenuManager.m_PrefsSkinFile,DEFAULT_SKIN_NAME);
            strcpy(FrontEndMenuManager.m_aSkinName,DEFAULT_SKIN_NAME);
        }
    }
}
#endif
void ApplySwitch(re3mod::CollectionMod& mod)
{
#ifdef INTEGRATED_BETA
    if(mod.enabled && !RncPlugin::available(mod.id.c_str())) return;
    if(BetaLive::supported(mod.id)) {
        if(BetaLive::apply(mod.id,mod.enabled)) {
            if(mod.id==ModData::MenuOwner("cast")) SkinSwitches()=AppearanceSwitches();
            if(mod.id!=ModData::MenuOwner("mode") || !BetaLiveScriptPending())mod.applied=mod.enabled;
        }
        return;
    }
#endif
#ifdef COLLECTION_EXTERNAL_TRAINER
    if (mod.id == ModData::MenuOwner("trainer")) {
        if (!::CollectionTrainerToggle(mod.enabled)) return;
    } else
#endif
#ifdef INTEGRATED_BETA
    if (mod.id == ModData::NativeOwner("VehicleDynamics")) {
        VehicleDynamics::Toggle(mod.enabled);
    } else
#endif
    if (mod.id == ModData::ResourceBinding("antenna")) {
        CollectionFeatures::VehicleAntennas() = mod.enabled;
    } else if (mod.id == ModData::NativeOwner("FusionFix")) {
        CollectionFeatures::FusionFixes() = mod.enabled;
    } else if (mod.id == ModData::NativeOwner("ManualReload")) {
        CollectionFeatures::ManualReload() = mod.enabled;
    }
#ifdef COLLECTION_PIXEL_SWITCH
    else if (mod.id == ModData::NativeOwner("ProjectedShadows")) {
#if !defined(COLLECTION_MENU_VICE) && !defined(INTEGRATED_BETA)
        if (mod.enabled && CollectionFeatures::BetaAmbientOcclusion()) return;
#endif
        if ((mod.enabled && FrontEndMenuManager.m_nPrefsMSAALevel) || !CollectionPixelToggle(mod.enabled)) return;
    }
#endif
#ifdef COLLECTION_RADIO_SWITCHES
#ifdef AUDIO_OAL
    else if (mod.id == ModData::MenuOwner("world-sounds")) {
        if (!SampleManager.ReloadCollectionSoundBanks(mod.enabled)) return;
    }
#endif
    else if (mod.id == ModData::MenuOwner("world-language")) {
        if (ModData::MenuOwner("resource-provider").empty()) return;
        const auto resources = std::filesystem::path(profile.root) / "modloader" / ModData::MenuOwner("resource-provider") / "models";
        const char* variant = mod.enabled ? "on-" : "off-";
        for (const char* language : {"english.gxt", "french.gxt", "german.gxt", "italian.gxt", "spanish.gxt"})
            if (CollectionLanguage::File(variant, language).empty()) return;
        const auto stencil = resources / "gta2k-stencil.txd";
        const auto widths = resources / "gta2k-stencil-widths.dat";
        const auto asset = CollectionLanguage::File("on-", "gta2k-stencil.txd");
        const auto metrics = CollectionLanguage::File("on-", "gta2k-stencil-widths.dat");
        if (asset.empty() || metrics.empty()) return;
        if (mod.enabled) {
            std::error_code error;
            std::filesystem::create_directories(resources, error);
            if (error || !CopyFileW(std::filesystem::u8path(asset).c_str(), stencil.c_str(), TRUE)) return;
            if (!CopyFileW(std::filesystem::u8path(metrics).c_str(), widths.c_str(), TRUE)) {
                DeleteFileW(stencil.c_str());
                return;
            }
        } else {
            auto inactive = stencil;
            inactive += L".inactive";
            if (!MoveFileExW(stencil.c_str(), inactive.c_str(), MOVEFILE_REPLACE_EXISTING)) return;
            if (!DeleteFileW(widths.c_str())) {
                MoveFileExW(inactive.c_str(), stencil.c_str(), MOVEFILE_REPLACE_EXISTING);
                return;
            }
            DeleteFileW(inactive.c_str());
        }
        CollectionLanguage::Variant() = variant;
        int16_t table[3][193];
        const bool available = CFont::ModMetrics(table[0], false);
        if (available) {
            Re3ReleaseCampaignFonts(table);
            CFont::ModMetrics(table[0], true);
        }
        Re3HudRendererRelease();
        FrontEndMenuManager.m_bFrontEnd_ReloadObrTxtGxt = true;
        FrontEndMenuManager.InitialiseChangedLanguageSettings();
        if (CFont::ModIsLatin() && CFont::ModMetrics(table[0], false)) {
            Re3InitialiseCampaignFonts(table);
            CFont::ModMetrics(table[0], true);
        }
    }
    else if (mod.id == CollectionFeatures::FeatureOwner("WorldPedBehaviour")) {
        const auto dir = std::filesystem::path(profile.root) / "collection-live" / mod.id;
        const std::string variant = mod.enabled ? "on-" : "off-";
        for (const char* name : {"ped.dat", "pedstats.dat", "pedgrp.dat", "fistfite.dat"})
            if (!std::filesystem::is_regular_file(dir / (variant + name))) return;
        CollectionFeatures::WorldPedBehaviour() = mod.enabled;
        CollectionFeatures::WorldPedTablesSelected() = true;
        if (!FrontEndMenuManager.m_bGameNotLoaded) {
            CPedType::LoadPedData();
            CPedStats::LoadPedStats();
            CPopulation::LoadPedGroups();
            CPed::LoadFightData();
        }
    }
    else if (mod.id == ModData::MenuOwner("world-weapons")) {
        const auto dir = std::filesystem::path(profile.root) / "collection-live" / mod.id;
        const std::string variant = mod.enabled ? "on-" : "off-";
        const auto geometry = dir / (variant + "weapons.dff");
        if (!std::filesystem::is_regular_file(geometry) ||
            !std::filesystem::is_regular_file(dir / (variant + "weapon.dat")) ||
            FrontEndMenuManager.m_bGameNotLoaded) return;
        if (!CollectionSetGenericGeometry(geometry.u8string().c_str(), nullptr)) return;
        CollectionFeatures::WorldWeaponTable() = ModData::LivePath("world-weapons", variant + "weapon.dat");
        CWeaponInfo::LoadWeaponData();
    }
    else if (mod.id == ModData::MenuOwner("world-people")) {
        if (!CollectionSetPedestrianModels(mod.enabled)) return;
    }
    else if (mod.id == ModData::MenuOwner("world-vehicles")) {
        if (!CollectionSetVehicleModels(mod.enabled)) return;
    }
    else if (mod.id == CollectionFeatures::FeatureOwner("WorldMaterials")) {
        if (!CollectionFeatures::Enabled("GTA_COLLECTION_WORLD_MATERIALS")) return;
        CollectionFeatures::WorldMaterials() = mod.enabled;
    }
    else if (mod.id == ModData::MenuOwner("world-controls")) {
        const auto dir = std::filesystem::path(profile.root) / "collection-live" / mod.id;
        if (!std::filesystem::is_directory(dir / "off") || !std::filesystem::is_regular_file(dir / "on/pcbtns.txd")) return;
        CollectionControllerArt::Variant() = mod.enabled ? "on" : "off";
#ifdef EX_PC_KEY_ICONS
        CFont::LoadPCKeys("MODELS/PCBTNS.TXD");
#endif
#ifdef GAMEPAD_MENU
        if (FrontEndMenuManager.m_bSpritesLoaded) {
            CTxdStore::PushCurrentTxd();
            FrontEndMenuManager.LoadController(FrontEndMenuManager.m_PrefsControllerType);
            CTxdStore::PopCurrentTxd();
        }
#endif
    }
    else if (mod.id == ModData::MenuOwner("world-weather") || mod.id == ModData::MenuOwner("world-handling") ||
             (mod.id == ModData::MenuOwner("early-weather") && CollectionFeatures::MountedWorld())) {
        if (!ApplyWorldTable(mod)) return;
    }
    else if (mod.id == CollectionFeatures::FeatureOwner("PosterLoading") && CollectionFeatures::MountedWorld()) {
        CollectionFeatures::PosterLoading() = mod.enabled;
        DestroySplashScreen();
    }
    else if (CollectionFeatures::MountedWorld() &&
             Re3CampaignSetStation(mod.id.c_str(), mod.enabled)) {
        // Audio already playing finishes or retunes through the normal music manager.
    }
#endif
#ifndef COLLECTION_MENU_VICE
    else if (auto pack=StreamedModels().enabled.find(mod.id);pack!=StreamedModels().enabled.end()) pack->second=mod.enabled;
    else if (mod.id == CollectionFeatures::FeatureOwner("BetaLogo")) {
        if (!std::filesystem::is_regular_file(std::filesystem::path(profile.root)/"collection-live" / mod.id / "logo.txd")) return;
        CollectionFeatures::BetaLogo() = mod.enabled;
    }
    else if (mod.id == CollectionFeatures::FeatureOwner("BetaPlayer")) {
        if (!std::filesystem::is_regular_file(std::filesystem::path(profile.root)/"collection-live" / mod.id / "player.dff")) return;
        CollectionFeatures::BetaPlayer()=mod.enabled;
#ifdef COLLECTION_RADIO_SWITCHES
        RefreshCharacterSelection(true);
#endif
    }
    else if (mod.id == ModData::MenuOwner("ped-tables")) {
        const auto dir = std::filesystem::path(profile.root) / "collection-live" / mod.id;
        for(const char* file : {"ped.dat","pedstats.dat","pedgrp.dat"})
            if(!std::filesystem::is_regular_file(dir / ((mod.enabled ? std::string("on-") : std::string("off-"))+file)))return;
        CollectionFeatures::PedDataVariant()=int(mod.enabled);
        if(!FrontEndMenuManager.m_bGameNotLoaded){
            CPedType::LoadPedData();
            CPedStats::LoadPedStats();
            CPopulation::LoadPedGroups();
        }
    }
    else if(mod.id == CollectionFeatures::FeatureOwner("GtaRadar")){
#ifdef COLLECTION_RADIO_SWITCHES
        if(!std::filesystem::is_regular_file(std::filesystem::path(profile.root)/"collection-live" / mod.id / "on"))return;
        CollectionFeatures::GtaRadar()=mod.enabled;
        Re3ReloadCollectionRadar();
        if(FrontEndMenuManager.m_bSpritesLoaded){FrontEndMenuManager.UnloadTextures();FrontEndMenuManager.LoadAllTextures();}
#else
        return;
#endif
    }
    else if(mod.id == CollectionFeatures::FeatureOwner("AlphaMap")){
        if(!std::filesystem::is_regular_file(std::filesystem::path(profile.root)/"collection-live" / mod.id / "on"))return;
        CollectionFeatures::AlphaMap()=mod.enabled;
        if(FrontEndMenuManager.m_bSpritesLoaded){
            FrontEndMenuManager.UnloadTextures();
            FrontEndMenuManager.LoadAllTextures();
        }
    }
    else if (mod.id == CollectionFeatures::FeatureOwner("BetaFonts")) CollectionFeatures::BetaFonts() = mod.enabled;
    else if (mod.id == CollectionFeatures::FeatureOwner("BetaBlips")) CollectionFeatures::BetaBlips() = mod.enabled;
    else if (mod.id == CollectionFeatures::FeatureOwner("BetaHud")) CollectionFeatures::BetaHud() = mod.enabled;
    else if (MenuData().valid && (mod.id == MenuData().provider || mod.id == MenuData().row)) {
        if (!ReloadBetaMenu(mod.enabled)) return;
    }
    else if (mod.id == ModData::MenuOwner("handling-hook")) {
        if (!ReloadBetaHandling(mod.enabled)) return;
    }
    else if (mod.id == CollectionFeatures::FeatureOwner("BetaNoCameraShake")) CollectionFeatures::BetaNoCameraShake() = mod.enabled;
    else if (mod.id == CollectionFeatures::FeatureOwner("BetaPagerHelpEnabled")) {
        const auto root = std::filesystem::path(profile.root);
        if (mod.enabled && !std::filesystem::is_regular_file(root / "collection-live" / mod.id / "on") &&
            !std::filesystem::is_regular_file(root / "data/pagerhelp.dat")) return;
        CollectionFeatures::BetaPagerHelpEnabled() = mod.enabled;
    }
    else if (mod.id == CollectionFeatures::FeatureOwner("BetaCredits"))
        CollectionFeatures::BetaCredits() = mod.enabled;
    else if (mod.id == CollectionFeatures::FeatureOwner("BetaSceneSkip"))
        CollectionFeatures::BetaSceneSkip() = mod.enabled;
    else if (mod.id == ModData::MenuOwner("loading")) {
        if (!StoryLoadingSwitch::Select(profile.root, mod.enabled)) return;
    }
    else if (mod.id == ModData::MenuOwner("interface")) {
        if (!ApplyBetaInterface(mod)) return;
    }
#ifdef COLLECTION_PIXEL_SWITCH
    else if (mod.id == CollectionFeatures::FeatureOwner("BetaAmbientOcclusion")) {
        if (mod.enabled && (FrontEndMenuManager.m_nPrefsMSAALevel || !CollectionBetaAoSupported())) return;
        CollectionFeatures::BetaAmbientOcclusion() = mod.enabled;
    }
#endif
    else if (mod.id == CollectionFeatures::FeatureOwner("LongerLoadingScreens")) CollectionFeatures::LongerLoadingScreens() = mod.enabled;
    else if (mod.id == CollectionFeatures::FeatureOwner("BetaPause")) CollectionFeatures::BetaPause() = mod.enabled;
#endif
#ifdef COLLECTION_FOREVER_SWITCHES
    else if (auto pack=SkinBitmaps().enabled.find(mod.id);pack!=SkinBitmaps().enabled.end()) {
        pack->second=mod.enabled;
        if (mod.id == CollectionFeatures::FeatureOwner("ViceBetaSkins")) CollectionFeatures::ViceBetaSkins() = mod.enabled;
        if(!FrontEndMenuManager.m_bGameNotLoaded) CWorld::Players[0].LoadPlayerSkin();
    }
    else if (mod.id == ModData::MenuOwner("radio-stream")) {
        const auto variant = mod.enabled ? "on.adf" : "off.adf";
        if (!std::filesystem::is_regular_file(std::filesystem::path(profile.root) / "collection-live" / mod.id / variant)) return;
        CollectionFeatures::FlashVariant() = int(mod.enabled);
    }
    else if(mod.id == CollectionFeatures::FeatureOwner("Travel") || mod.id == CollectionFeatures::FeatureOwner("Cabin")){
        if(!CollectionFeatures::ForeverCampaign() || !std::filesystem::is_directory(std::filesystem::path(profile.root)/"collection-live"/mod.id))return;
        (mod.id == CollectionFeatures::FeatureOwner("Travel") ? CollectionFeatures::Travel() : CollectionFeatures::Cabin())=mod.enabled;
    }
    else if (mod.id == CollectionFeatures::FeatureOwner("LibertyTraffic") || mod.id == CollectionFeatures::FeatureOwner("LibertyPedestrians")) {
        if (!CollectionFeatures::ForeverCampaign()) return;
        auto& state = mod.id == CollectionFeatures::FeatureOwner("LibertyTraffic") ? CollectionFeatures::LibertyTraffic() : CollectionFeatures::LibertyPedestrians();
        state = mod.enabled;
    }
    else if (mod.id == CollectionFeatures::FeatureOwner("ForeverMenu") || mod.id == CollectionFeatures::FeatureOwner("ForeverRadar")) {
        const auto source = std::filesystem::path(profile.root) / "collection-live" / mod.id / "on";
        if (!std::filesystem::is_regular_file(source)) return;
        const bool menu = mod.id == CollectionFeatures::FeatureOwner("ForeverMenu");
        if (mod.enabled) {
            const auto file = source.u8string();
            if (!(menu ? WorldUi::Load(file.c_str()) : WorldRadar::Load(file.c_str()))) return;
        } else if (menu) WorldUi::Shutdown();
        else WorldRadar::Shutdown();
        (menu ? CollectionFeatures::ForeverMenu() : CollectionFeatures::ForeverRadar()) = mod.enabled;
    }
#endif
    else if (mod.id == CollectionFeatures::FeatureOwner("ExtraWeapons") || mod.id == CollectionFeatures::FeatureOwner("ExtraWheels")) {
        const bool wheels=mod.id == CollectionFeatures::FeatureOwner("ExtraWheels");
        const auto dir=std::filesystem::path(profile.root)/"collection-live"/mod.id/(mod.enabled?"on":"off");
        const auto mesh=(dir/(wheels?"wheels.dff":"weapons.dff")).string();
        const auto txd=(dir/"wheels.txd").string();
        if(!std::filesystem::is_regular_file(mesh))return;
        if(!FrontEndMenuManager.m_bGameNotLoaded && !CollectionSetGenericGeometry(mesh.c_str(),wheels?txd.c_str():nullptr))return;
        CollectionFeatures::GenericPack(wheels)=mod.enabled;
        if(!FrontEndMenuManager.m_bGameNotLoaded){
#ifdef COLLECTION_MENU_VICE
            CVehicleModelInfo::DeleteVehicleColourTextures();
            CVehicleModelInfo::LoadVehicleColours();
#else
            CWeaponInfo::Initialise();
#endif
        }
    }
#ifdef COLLECTION_RADIO_SWITCHES
    else if (mod.id == CollectionFeatures::FeatureOwner("GtaMenu")) {
        if (!CollectionFeatures::MountedWorld()) return;
        CollectionFeatures::GtaMenuRequested()=mod.enabled;
    }
    else if (mod.id == CollectionPlacementProvider()) {
        const auto folder=std::filesystem::path(profile.root)/"collection-live"/mod.id;
        if(!std::filesystem::is_regular_file(folder/"placements") || !CollectionPortlandProps(mod.enabled))return;
    }
#endif
    else if (auto owner = SkinSwitches().enabled.find(mod.id); owner != SkinSwitches().enabled.end())
    {
#ifdef COLLECTION_RADIO_SWITCHES
        // Release live entities and renderer/audio leases while the old service is accessible.
        if (!mod.enabled && mod.id == CollectionFeatures::FeatureOwner("Industry")) Re3IndustryReset();
        if (!mod.enabled && mod.id == CollectionFeatures::FeatureOwner("Portraits")) Re3DialogueRelease();
        if (!mod.enabled && mod.id == CollectionFeatures::FeatureOwner("StreetMusic")) Re3BuskersReset();

#endif
        owner->second = mod.enabled;
#ifdef COLLECTION_RADIO_SWITCHES
        if(!mod.enabled)RefreshCharacterSelection(false);
        if (mod.id == CollectionFeatures::FeatureOwner("DarkelActive")) CollectionFeatures::DarkelRequested()=mod.enabled;
        if (mod.id == CollectionFeatures::FeatureOwner("ReclinedPoses")) CollectionFeatures::ReclinedPoses()=mod.enabled;
        if (mod.id == CollectionFeatures::FeatureOwner("WeaponEffects")) {
            CollectionFeatures::WeaponEffects()=mod.enabled;
            Re3HudRendererRelease();
        }
        if (mod.id == CollectionFeatures::FeatureOwner("FirstPersonPack") || mod.id == CollectionFeatures::FeatureOwner("DeformationPack")) {
            const bool camera = mod.id == CollectionFeatures::FeatureOwner("FirstPersonPack");
            const auto* api=Re3GetModApi(1);
            if(!api || !api->service || !api->service(camera ? "gta2k-first-person" : "gta2k-vehicle-deformation",1)){
                owner->second=!mod.enabled;return;
            }
            if(camera){
                if(!mod.enabled)re3mod::FirstPersonReset();
                CollectionFeatures::FirstPersonPack()=mod.enabled;
            }else{
                if(!mod.enabled)Re3VehicleShapeSuspend(true);
                CollectionFeatures::DeformationPack()=mod.enabled;
                if(mod.enabled){Re3VehicleShapeSuspend(false);Re3VehicleShapeConfigure(true);}
            }
        }
        if (mod.id == CollectionFeatures::FeatureOwner("Industry")) CollectionFeatures::Industry() = mod.enabled;
        if (mod.id == CollectionFeatures::FeatureOwner("Portraits")) CollectionFeatures::Portraits() = mod.enabled;
        const auto service = ResourceAction("service", mod.id);
        if (service == "radio") Re3CampaignRadioRelease();
        if (service == "menu" || service == "menu-hud") Re3CampaignMenuArtRelease();
        if (service == "hud" || service == "menu-hud") Re3HudRendererRelease();
        if (service == "effects") Re3FireReloadCollectionBanks(CollectionReloadParticleTextures);
        if (service == "particles") Re3FireReloadCollectionBanks();
        if (service == "timecycle") {
            static signed char preferred = 0;
            if (!mod.enabled) preferred = Gta2kTimecycle;
            const auto next = mod.enabled ? preferred : 0;
            if (next != Gta2kTimecycle) Gta2kTimecycleChanged(Gta2kTimecycle, next);
            if (next != Gta2kTimecycle) { owner->second = !mod.enabled; return; }
        }
#endif
    }
#if defined(RW_D3D9)
    else if (mod.id == ModData::MenuOwner("particles") || mod.id == ModData::MenuOwner("particle-textures") || mod.id == ModData::MenuOwner("world-particles")) {
        const auto dir = std::filesystem::path(profile.root) / "collection-live" / mod.id;
        const std::string variant = mod.enabled ? "on" : "off";
        const bool world = mod.id == ModData::MenuOwner("world-particles");
        const auto dictionary = dir/(world ? variant + "-particle.txd" : variant);
#ifndef COLLECTION_MENU_VICE
        if (!std::filesystem::is_regular_file(dir/(variant + (world ? "-particle.cfg" : ".cfg")))) return;
#endif
        if (!std::filesystem::is_regular_file(dictionary)) return;
        const int slot=CTxdStore::FindTxdSlot("particle");
        if(slot>=0 && CTxdStore::GetSlot(slot)->texDict){
            if(!ReloadParticleDictionary(dictionary))return;
        }else if(!FrontEndMenuManager.m_bGameNotLoaded)return;
        const auto& role = ModData::MenuOperation(mod.id);
        CollectionFeatures::ParticleDictionary() = ModData::LivePath(role, dictionary.filename().string());
#ifndef COLLECTION_MENU_VICE
        CollectionFeatures::ParticleConfig() = ModData::LivePath(role, variant + (world ? "-particle.cfg" : ".cfg"));
        if (!FrontEndMenuManager.m_bGameNotLoaded) CParticle::ReloadConfig();
#endif
    }
#endif
    else if (!ApplyLiveFile(mod)) return;
    mod.applied = mod.enabled;
}
void ApplyMenuChange(re3mod::CollectionMod& mod)
{
    ApplySwitch(mod);
    OrderModList();
}

void ToggleMod(int8 action)
{
    if (action == FEOPTION_ACTION_FOCUSLOSS) return;
    auto& mod = mods[selectedMod];
    if (CollectionFeatures::MountedWorld()) {
        const auto change=LoaderFunction<int(*)(const char*,int,int)>("Re3ModMenuChange");
        const auto read=LoaderFunction<int(*)(unsigned,char*,unsigned,int*,int*,int*)>("Re3ModMenuRead");
        const auto count=LoaderFunction<unsigned(*)()>("Re3ModMenuCount");
        if(change && read && count)for(unsigned i=0,n=count();i<n;++i){
            char label[512]={};int enabled=0,priority=0,restart=0;
            if(read(i,label,sizeof(label),&enabled,&priority,&restart) && mod.name==label){
                if(change(label,!enabled,(!enabled && !priority)?50:priority)){
                    mod.enabled=!enabled;
                    ApplyMenuChange(mod);
                }
                return;
            }
        }
    }
#ifdef INTEGRATED_BETA
    if(!mod.enabled && !RncPlugin::available(mod.id.c_str()))return;
    if(!mod.enabled && RequiresDepthTexture(mod.id) &&
       FrontEndMenuManager.m_nPrefsMSAALevel) return;
    if(!mod.enabled && mod.id==ModData::MenuOwner("depth") && !CollectionBetaAoSupported())return;
#endif
    const char* other = menuApi->alternative(mod.id.c_str());
    re3mod::CollectionMod* replaced = nullptr;
    if (!mod.enabled && other) {
        for (auto& item : mods) if (item.id == other && item.enabled) {
            replaced = &item;
            item.enabled = false;
            break;
        }
    }
    const int oldPriority = mod.priority;
    const bool previousState = mod.enabled;
    if (!mod.enabled && !mod.priority) mod.priority = 50;
    mod.enabled = !mod.enabled;
    if (!profile.Write()) {
        mod.priority = oldPriority;
        mod.enabled = !mod.enabled;
        if (replaced) replaced->enabled = true;
        return;
    }
    if (replaced) ApplySwitch(*replaced);
    ApplyMenuChange(mod);
#ifdef INTEGRATED_BETA
    // Do not save an unsuccessful hot change as enabled. The only intentional
    // difference between requested and applied state is the pending script.
    if((mod.applied != mod.enabled || (replaced && replaced->applied != replaced->enabled)) &&
       !(mod.id==ModData::MenuOwner("mode") && BetaLiveScriptPending())) {
        std::ofstream("live-errors.txt",std::ios::app) << mod.id << " apply failed\n";
        mod.enabled = previousState;
        mod.priority = oldPriority;
        if(replaced)replaced->enabled = true;
        if(profile.Write()){
            if(replaced)ApplySwitch(*replaced);
            ApplySwitch(mod);
        }
        OrderModList();
    }
#endif
}

#ifdef INTEGRATED_BETA
void ChangePriority(int8 action)
{
    if (action == FEOPTION_ACTION_FOCUSLOSS) return;
    auto& mod = mods[selectedMod];
    const int old = mod.priority;
    mod.priority = action == FEOPTION_ACTION_SELECT ? 50 :
        std::clamp(old + (action == FEOPTION_ACTION_LEFT ? -1 : 1), 0, 100);
    if (old == mod.priority) return;
    if (!mod.priority && mod.enabled) {
        ToggleMod(FEOPTION_ACTION_SELECT);
        if (mod.enabled) {
            mod.priority = old;
            profile.Write();
        }
    } else if (!profile.Write()) {
        mod.priority = old;
    } else if (mod.enabled && BetaLive::supported(mod.id) && !BetaLive::apply(mod.id,true)) {
        // Resolve once more using the previous priorities. The composer reads
        // the complete transaction, including all earlier menu edits.
        mod.priority = old;
        if(!profile.Write() || !BetaLive::apply(mod.id,true))
            std::ofstream("live-errors.txt",std::ios::app) << mod.id << " priority rollback failed\n";
    }
}
#endif

wchar* Inactive(bool* disabled, bool)
{
    *disabled = true;
    return nullptr;
}

template<int Direction> void ShiftPage(int8 action)
{
    if (action == FEOPTION_ACTION_SELECT)
        firstMod = ModOffset(firstMod + Direction * visibleMods);
}

int AddScreen(const char* key, int parent, int step)
{
#ifdef COLLECTION_MENU_VICE
    const auto& settings = *aScreens[MENUPAGE_ENHANCEMENTS].layout;
    int screen = FrontendScreenAdd(key, parent, step, false);
    auto& layout = *aScreens[screen].layout;
    layout.startX = settings.startX;
    layout.startY = settings.startY;
    layout.xMargin = settings.xMargin;
    return screen;
#else
    // Extended reserves the enhancements page for optional settings providers.
    static const CCustomScreenLayout fallback = { MENUSPRITE_MAINMENU, 50, 0, 20, FONT_HEADING,
        FESCREEN_LEFT_ALIGN, true, MEDIUMTEXT_X_SCALE, MEDIUMTEXT_Y_SCALE };
    const auto* layout = aScreens[MENUPAGE_ENHANCEMENTS].layout;
    const auto& settings = layout ? *layout : fallback;
    return FrontendScreenAdd(key, settings.sprite, parent, settings.columnWidth, settings.headerHeight, step,
                             settings.font, settings.fontScaleX, settings.fontScaleY, settings.alignment, false);
#endif
}
void AddLink(const char* key, int target, bool options = false)
{
#ifdef COLLECTION_MENU_VICE
    FrontendOptionAddBuiltinAction(key, 0, 0, options ? MENUALIGN_CENTER : MENUALIGN_LEFT, MENUACTION_CHANGEMENU, target);
#else
    (void)options;
    FrontendOptionAddBuiltinAction(key, MENUACTION_CHANGEMENU, target);
#endif
}
void AddAction(const char* key, DrawFunc draw, ButtonPressFunc action)
{
#ifdef COLLECTION_MENU_VICE
    FrontendOptionAddDynamic(key, 0, 0, MENUALIGN_LEFT, draw, nullptr, action);
#else
    FrontendOptionAddDynamic(key, draw, nullptr, action);
#endif
}
#ifdef INTEGRATED_BETA
static bool sceneryEnabled;
static wchar* DrawScenery(bool*,bool){return TheText.Get(sceneryEnabled?"FEM_ON":"FEM_OFF");}
static void ToggleScenery(int8 action){
    if(action!=FEOPTION_ACTION_FOCUSLOSS)sceneryEnabled=ScenerySetting(!sceneryEnabled);
}
static bool startupVideosSkipped;
static wchar* DrawStartupVideos(bool*, bool)
{
    return TheText.Get(startupVideosSkipped ? "FEM_ON" : "FEM_OFF");
}

static void ToggleStartupVideos(int8 action)
{
    if (action == FEOPTION_ACTION_FOCUSLOSS) return;
    const auto set = RncPlugin::resolve<bool(*)(const char*,bool)>("SkipStartupVideos", "SetEnabled");
    if (set && set(Re3ControlIniPath(), !startupVideosSkipped))
        startupVideosSkipped = !startupVideosSkipped;
}
#endif

void RegisterRow(ModMenu::Page page, ModMenu::Action action, int index, const char* key)
{
    static int current = -1;
    const int screens[] = {configuration, modifications, detail};
    const int parents[] = {MENUPAGE_OPTIONS, configuration, modifications};
    if (current != page) {
        FrontendOptionSetCursor(screens[page], 0);
        current = page;
    }
    constexpr DrawFunc config[] = {DrawConfig<0>, nullptr, DrawConfig<2>, DrawConfig<3>, DrawConfig<4>, DrawConfig<5>};
    constexpr ButtonPressFunc change[] = {SetConfig<0>, nullptr, SetConfig<2>, SetConfig<3>, SetConfig<4>, SetConfig<5>};
    constexpr DrawFunc draw[] = {DrawMod<0>, DrawMod<1>, DrawMod<2>, DrawMod<3>, DrawMod<4>,
                                 DrawMod<5>, DrawMod<6>, DrawMod<7>,
#ifndef COLLECTION_MENU_VICE
                                 DrawMod<8>,
                                 DrawMod<9>, DrawMod<10>, DrawMod<11>, DrawMod<12>,
                                 DrawMod<13>, DrawMod<14>, DrawMod<15>
#endif
    };
    constexpr ButtonPressFunc press[] = {SelectMod<0>, SelectMod<1>, SelectMod<2>, SelectMod<3>, SelectMod<4>,
                                         SelectMod<5>, SelectMod<6>, SelectMod<7>,
#ifndef COLLECTION_MENU_VICE
                                         SelectMod<8>,
                                         SelectMod<9>, SelectMod<10>, SelectMod<11>, SelectMod<12>,
                                         SelectMod<13>, SelectMod<14>, SelectMod<15>
#endif
    };
    static_assert(sizeof(draw)/sizeof(draw[0]) == visibleMods && sizeof(press)/sizeof(press[0]) == visibleMods);
    switch (action) {
    case ModMenu::Config: AddAction(key, config[index], change[index]); break;
    case ModMenu::Refresh: AddAction(key, nullptr, Refresh); break;
    case ModMenu::List:
#ifdef INTEGRATED_BETA
        if(RncPlugin::available(ModData::NativeOwner("SceneryLODs"))){
            sceneryEnabled=ScenerySetting(-1);
            AddAction("ML_LODS",DrawScenery,ToggleScenery);
        }
        if (auto read = RncPlugin::resolve<bool(*)(const char*)>("SkipStartupVideos", "Enabled")) {
            startupVideosSkipped = read(Re3ControlIniPath());
            AddAction("ML_SKIP", DrawStartupVideos, ToggleStartupVideos);
        }
#endif
#ifdef RNC_BETA_PACKS
        if (BetaPacks::active) { AddLink(key, BetaPacks::screen); break; }
#endif
        AddLink(key, modifications);
        break;
    case ModMenu::Back: AddLink(key, parents[page]); break;
    case ModMenu::Entry: AddAction(key, draw[index], press[index]); break;
    case ModMenu::Previous: AddAction(key, nullptr, ShiftPage<-1>); break;
    case ModMenu::Next: AddAction(key, nullptr, ShiftPage<1>); break;
    case ModMenu::Toggle: AddAction(key, DrawEnabled, ToggleMod); break;
    case ModMenu::Priority:
#ifdef INTEGRATED_BETA
        if (!CollectionFeatures::MountedWorld())
            AddAction(key, DrawPriority, ChangePriority);
#endif
        break;
    case ModMenu::Hint: AddAction(key, Inactive, nullptr); break;
    }
}
#ifdef RNC_BETA_PACKS
namespace BetaPacks {
void Parent(int page,int parent)
{
    auto& p = aScreens[page];
    p.m_PreviousPage[0] = p.m_PreviousPage[1] = parent;
    p.m_aEntries[GetNumberOfMenuOptions(page)-1].m_TargetMenu = parent;
}

template<int Group> wchar* Status(bool*,bool)
{
    static wchar value[128];
    int total = 0, enabled = 0;
    for (size_t i=0; i<groups.size(); ++i) if (groups[i] == Group) {
        ++total;
        if (mods[i].enabled) ++enabled;
    }
    if (catalog.groups[Group].single) return TheText.Get(enabled ? "FEM_ON" : "FEM_OFF");
    return Widen(catalog.Count(enabled, total),value);
}

template<int Group> void Enter(int8 action)
{
    if (action != FEOPTION_ACTION_SELECT) return;
    returnRow = FrontEndMenuManager.m_nCurrOption;
    if (catalog.groups[Group].single) {
        Parent(detail,screen);
        OpenDetail(int(std::find(groups.begin(),groups.end(),Group)-groups.begin()));
        return;
    }
    Parent(detail,modifications);
    section = Group;
    modSearch.clear();
    firstMod = 0;
    OrderModList();
    // Reuse the original callbacks. Move Back directly after the last
    // visible member so keyboard and mouse have the same valid range.
    auto& page = aScreens[modifications];
    page = completeList;
    int back = GetNumberOfMenuOptions(modifications)-1;
    page.m_aEntries[ModRows()] = page.m_aEntries[back];
    for (int i=ModRows()+1; i<=back; ++i) page.m_aEntries[i] = {};
    ChangeScreen(modifications);
    FrontEndMenuManager.m_nTotalListRow = 0;
}

template<int Group> void AddGroup()
{
    if (std::find(groups.begin(),groups.end(),Group) != groups.end())
        AddAction(keys[Group],Status<Group>,Enter<Group>);
}

void Install()
{
    auto& page = aScreens[screen];
    page = {};
    std::strcpy(page.m_ScreenName,"ML_PACK");
    page.layout = aScreens[modifications].layout;
    page.m_PreviousPage[0] = page.m_PreviousPage[1] = configuration;
    FrontendOptionSetCursor(screen,0);
    AddGroup<0>(); AddGroup<1>(); AddGroup<2>(); AddGroup<3>();
    AddGroup<4>(); AddGroup<5>(); AddGroup<6>(); AddGroup<7>();
    AddGroup<8>(); AddGroup<9>(); AddGroup<10>();
    AddLink("FEDS_TB",configuration);
    Parent(modifications,screen);
    completeList = aScreens[modifications];
}
}
#endif
#ifdef COLLECTION_PIXEL_OPTIONS
#include "CollectionPixelOptions.inc"
#include "CollectionShadowOptions.inc"
#endif
}

#ifdef INTEGRATED_BETA
int CollectionModMenu::ConfigurationPage() { return configuration; }
#endif

void CollectionModMenu::Install()
{
    const wchar_t* root = _wgetenv(L"GTA_COLLECTION_MOD_MENU");
    if (configuration != MENUPAGE_NONE || !root || !*root) return;
    if (!menuApi) menuApi = LoadMenu();
    if (!menuApi || (profile.root.empty() && !profile.Read(root))) return;
#ifdef INTEGRATED_BETA
    if (!CollectionFeatures::VehicleDynamicsAvailable())
        mods.erase(std::remove_if(mods.begin(), mods.end(), [](const auto& mod) {
            return mod.id == ModData::NativeOwner("VehicleDynamics");
        }), mods.end());
#endif
#ifdef RNC_BETA_PACKS
    BetaPacks::Prepare();
#endif
    OrderModList();
    if (lastOgScreen == MENUPAGES) {
#ifdef COLLECTION_MENU_VICE
        lastOgScreen = MENUPAGE_OUTRO;
#else
        lastOgScreen = MENUPAGE_UNK;
#endif
    }
    configuration = AddScreen("ML_F0HH", MENUPAGE_OPTIONS, 21);
    modifications = AddScreen("ML_FMHH", configuration, 22);
    detail = AddScreen("ML_FYHH", modifications, 25);
    FrontendOptionSetCursor(MENUPAGE_OPTIONS, -2);
    AddLink("ML_FEO", configuration, true);
#ifndef COLLECTION_MENU_VICE
    if (CollectionFeatures::FusionFixes() && !CollectionFeatures::BetaPause()) {
        FrontendOptionSetCursor(MENUPAGE_DISPLAY_SETTINGS, -3);
        const char* offOn[] = {"FEM_OFF", "FEM_ON"};
        FrontendOptionAddSelect("ML_BLUR", offOn, 2, &PauseBackdrop::blur, false, nil, "FusionFix", "MenuBlur");
        const char* rates[] = {"FEM_OFF", "ML_60", "ML_90", "ML_120", "ML_144"};
        const char* sizes[] = {"ML_X80", "ML_X90", "ML_X100", "ML_X110", "ML_X120"};
        FrontendOptionAddSelect("ML_RATE", rates, 5, &FusionOptions::menuRate, false, nil, "FusionFix", "MenuRateIndex");
        FrontendOptionAddSelect("ML_SUB", sizes, 5, &FusionOptions::subtitleSize, false, nil, "FusionFix", "SubtitleSizeIndex");
        FrontendOptionAddSelect("ML_LOCK", offOn, 2, &FusionOptions::lockStation, false, nil, "FusionFix", "LockRadioStation");
        FrontendOptionAddSelect("ML_FOV", sizes, 5, &FusionOptions::fieldOfView, false, nil, "FusionFix", "FovIndex");
    }
#endif

#ifdef COLLECTION_PIXEL_OPTIONS
    PixelOptions::Install();
    ShadowOptions::Install();
#endif
    menuApi->populate(RegisterRow, int(mods.size()), visibleMods, pages);
#ifdef RNC_BETA_PACKS
    if (BetaPacks::active) BetaPacks::Install();
#endif
}

#ifndef COLLECTION_MENU_VICE
#include "CollectionList.inc"

#ifdef RNC_QA
bool CollectionVerifyCreditsToggle()
{
    auto entry = std::find_if(mods.begin(), mods.end(), [](const auto& m) { return m.id == CollectionFeatures::FeatureOwner("BetaCredits"); });
    if (!menuApi || entry == mods.end()) return false;
    const int previous = selectedMod;
    const bool target = !entry->enabled;
    selectedMod = int(entry - mods.begin());
    ToggleMod(FEOPTION_ACTION_SELECT);
    selectedMod = previous;
    return entry->enabled == target && entry->applied == target && CollectionFeatures::BetaCredits() == target;
}

// The opt-in verifier writes only the scratch menu receipt. DirectBeta.Verify
// discards it before the launcher can commit any changes to the linked profiles.
static bool liveVerificationPending;
bool CollectionLiveStillVerifying() {return liveVerificationPending;}

bool CollectionVerifyLiveSwitches(bool frontend)
{
    if (!CollectionFeatures::Enabled("BETA_LIVE_CHECK")) return true;
    static bool checkedMenu = false;
    std::ofstream log("live-smoke.txt", checkedMenu || liveVerificationPending ? std::ios::app : std::ios::trunc);
    if (!log) return false;
    if (!menuApi || mods.empty()) { log << "FAIL missing native catalog\n"; return false; }
    bool ok = true;
    static std::vector<std::string> exercised;
    auto toggle = [&](re3mod::CollectionMod& mod) {
        const int previous = selectedMod;
        const bool requested = !mod.enabled;
        selectedMod = int(&mod - mods.data());
        ToggleMod(FEOPTION_ACTION_SELECT);
        selectedMod = previous;
        std::ifstream saved(std::filesystem::path(profile.root) / "collection-mod-changes.txt");
        std::string line;
        bool included = false, complete = false;
        while (std::getline(saved, line)) {
            if (line == mod.id) included = true;
            if (line == "# complete") complete = true;
        }
        return complete && included == requested && mod.enabled == requested;
    };
    auto cycle = [&](const char* id, const auto& observe) {
        auto entry = std::find_if(mods.begin(), mods.end(), [id](const auto& m) { return m.id == id; });
        if (entry == mods.end()) { log << id << " FAIL missing\n"; ok = false; return; }
        const bool original = entry->enabled;
        log << id << " initial=" << original << std::flush;
        const bool before = observe(original) && entry->applied == original;
        log << " before=" << before << std::flush;
        exercised.emplace_back(id);
        const bool changed = toggle(*entry) && entry->applied == !original && observe(!original);
        log << " toggled=" << changed << std::flush;
        const bool restored = (entry->enabled == original || toggle(*entry)) &&
            entry->applied == original && observe(original);
        const bool passed = before && changed && restored;
        log << " restored=" << restored << (passed ? " PASS" : " FAIL") << std::endl;
        ok &= passed;
    };
    auto flag = [&](const char* id, bool& value) {
        cycle(id, [&](bool expected) { return expected == value; });
    };
    using namespace CollectionFeatures;
#ifdef INTEGRATED_BETA
    if (Enabled("GTA_COLLECTION_CLASSIC")) {
        if (frontend) return true;
        log << "pid=" << GetCurrentProcessId() << std::endl;
        flag(CollectionFeatures::FeatureOwner("BetaHud"), BetaHud());
        flag(ModData::NativeOwner("ManualReload"), ManualReload());
        flag(CollectionFeatures::FeatureOwner("BetaSceneSkip"), BetaSceneSkip());
        if (std::any_of(mods.begin(), mods.end(), [](const auto& m) { return m.id == ModData::NativeOwner("VehicleDynamics"); }))
            flag(ModData::NativeOwner("VehicleDynamics"), VehicleDynamicsEnabled());
        cycle(CollectionFeatures::FeatureOwner("StreetMusic"), [](bool expected) {
            const auto& owners = SkinSwitches().enabled;
            auto current = owners.find(CollectionFeatures::FeatureOwner("StreetMusic"));
            return current != owners.end() && current->second == expected;
        });
        cycle(CollectionFeatures::FeatureOwner("Doors"), [](bool expected) {
            return BetaVisualMatches(CollectionFeatures::FeatureOwner("Doors"), expected);
        });
        cycle(CollectionFeatures::FeatureOwner("GoldBullion"), [](bool expected) {
            return BetaLive::modelChangeMatches(CollectionFeatures::FeatureOwner("GoldBullion"), expected);
        });
        cycle(ModData::MenuOwner("handling-hook").c_str(), [](bool expected) {
            return mod_HandlingManager.GetHandlingData(HANDLING_PATRIOT)->Flags ==
                   (expected ? 0x4003u : 0x4103u);
        });
        auto row = std::find_if(mods.begin(),mods.end(),[](const auto& m){return m.id==CollectionFeatures::FeatureOwner("Doors");});
        if (row != mods.end() && !row->enabled && row->priority == 50) {
            int before = selectedMod;
            selectedMod = int(row - mods.begin());
            ok &= toggle(*row);
            ChangePriority(FEOPTION_ACTION_RIGHT);
            ok &= row->priority == 51 && row->enabled && BetaVisualMatches(row->id.c_str(),true);
            ChangePriority(FEOPTION_ACTION_SELECT);
            ok &= row->priority == 50 && toggle(*row) && !row->enabled && BetaVisualMatches(row->id.c_str(),false);
            selectedMod = before;
            log << "priority 50-51-50 " << (ok ? "PASS" : "FAIL") << std::endl;
        }
        log << (ok ? "PASS" : "FAIL") << std::endl;
        return ok && bool(log);
    }
#endif
    if (!liveVerificationPending) {
    if (!checkedMenu) {
        log << "pid=" << GetCurrentProcessId() << std::endl;
        if (!MenuData().valid) return false;
        const auto& betaMenuArt = MenuData().art;
        RwTexture* previous[ARRAY_SIZE(betaMenuArt)] = {};
        log << (frontend ? "frontend sprites=4\n" : "direct startup, staged menu atlas\n");
        cycle(MenuData().row.c_str(), [&](bool expected) {
            const char* file = BetaMenuFile();
            if (file ? std::strcmp(file, BetaMenuVariant(expected)) != 0 :
                       Component(MenuData().provider.c_str(), false) != expected) return false;
            if (!frontend) return true;
            if (!FrontEndMenuManager.m_bSpritesLoaded) return false;
            for (int i = 0; i < ARRAY_SIZE(betaMenuArt); ++i) {
                const auto& item = betaMenuArt[i];
                auto* texture = FrontEndMenuManager.m_aMenuSprites[item.sprite].m_pTexture;
                if (!texture || texture == previous[i] || _stricmp(RwTextureGetName(texture), item.texture)) return false;
                previous[i] = texture;
            }
            return true;
        });
        if (frontend) { checkedMenu = ok; return ok && bool(log); }
    }
    flag(CollectionFeatures::FeatureOwner("BetaHud"), BetaHud());
    if (std::any_of(mods.begin(), mods.end(), [](const auto& m) { return m.id == CollectionFeatures::FeatureOwner("BetaBlips"); }))
        flag(CollectionFeatures::FeatureOwner("BetaBlips"), BetaBlips());
    flag(CollectionFeatures::FeatureOwner("BetaFonts"), BetaFonts());
#ifdef INTEGRATED_BETA
    if(Enabled("BETA_LIVE_CHECK")){
        const bool skins=BetaVerifyClaude();
        log << "Claude default and Alex selection " << (skins?"PASS":"FAIL") << std::endl;
        ok &= skins;
    }
#endif
    flag(CollectionFeatures::FeatureOwner("BetaPlayer"), BetaPlayer());
    flag(CollectionFeatures::FeatureOwner("BetaNoCameraShake"), BetaNoCameraShake());
    flag(CollectionFeatures::FeatureOwner("BetaPagerHelpEnabled"), BetaPagerHelpEnabled());
    if (std::any_of(mods.begin(), mods.end(), [](const auto& m) { return m.id==CollectionFeatures::FeatureOwner("BetaLogo"); }))
        flag(CollectionFeatures::FeatureOwner("BetaLogo"), BetaLogo());
    if (std::any_of(mods.begin(), mods.end(), [](const auto& m) { return m.id==CollectionFeatures::FeatureOwner("BetaSceneSkip"); }))
        flag(CollectionFeatures::FeatureOwner("BetaSceneSkip"), BetaSceneSkip());
    if (std::any_of(mods.begin(), mods.end(), [](const auto& m) { return m.id==CollectionFeatures::FeatureOwner("BetaCredits"); }))
        flag(CollectionFeatures::FeatureOwner("BetaCredits"), BetaCredits());
    if (BetaStory()) {
        cycle(ModData::MenuOwner("loading").c_str(), [&](bool expected) {
            // Repeat one slot deliberately to exercise cache invalidation.
            const auto& slots=StoryLoadingSwitch::Screens().slots;
            if(slots.empty())return false;
            auto* picture = LoadSplash(slots.back().c_str());
            return picture && picture->m_pTexture && RwTextureGetRaster(picture->m_pTexture) &&
                StoryLoadingSwitch::lastLoaded == int(expected) && !StoryLoadingSwitch::refresh;
        });
    }
    flag(ModData::NativeOwner("FusionFix"), FusionFixes());
    flag(ModData::NativeOwner("ManualReload"), ManualReload());
    if (std::any_of(mods.begin(), mods.end(), [](const auto& m) { return m.id == ModData::NativeOwner("VehicleDynamics"); }))
        flag(ModData::NativeOwner("VehicleDynamics"), VehicleDynamicsEnabled());
#ifdef COLLECTION_EXTERNAL_TRAINER
    cycle(ModData::MenuOwner("trainer").c_str(), CollectionTrainerMatches);
#endif
    cycle(CollectionFeatures::FeatureOwner("StreetMusic"), [](bool expected) {
        const auto& switches = SkinSwitches().enabled;
        const auto it = switches.find(CollectionFeatures::FeatureOwner("StreetMusic"));
        return it != switches.end() && it->second == expected;
    });
#ifdef COLLECTION_PIXEL_SWITCH
#ifdef INTEGRATED_BETA
    if (!FrontEndMenuManager.m_nPrefsMSAALevel &&
        std::any_of(mods.begin(), mods.end(), [](const auto& m){return m.id==ModData::NativeOwner("ProjectedShadows");}))
        cycle(ModData::NativeOwner("ProjectedShadows"), CollectionPixelMatches);
#else
    if (!FrontEndMenuManager.m_nPrefsMSAALevel && CollectionBetaAoSupported())
        flag(CollectionFeatures::FeatureOwner("BetaAmbientOcclusion"), BetaAmbientOcclusion());
    else log << CollectionFeatures::FeatureOwner("BetaAmbientOcclusion") << " SKIP depth unavailable\n";
    if (!FrontEndMenuManager.m_nPrefsMSAALevel && !BetaAmbientOcclusion())
        cycle(ModData::NativeOwner("ProjectedShadows"), CollectionPixelMatches);
    else log << ModData::NativeOwner("ProjectedShadows") << " SKIP incompatible depth settings\n";
#endif
#endif
    cycle(ModData::MenuOwner("handling-hook").c_str(), [&](bool expected) {
        const auto patriot = mod_HandlingManager.GetHandlingData(HANDLING_PATRIOT)->Flags;
        const auto barracks = mod_HandlingManager.GetHandlingData(HANDLING_BARRACKS)->Flags;
        const auto flatbed = mod_HandlingManager.GetHandlingData(HANDLING_FLATBED)->Flags;
        log << " flags=" << std::hex << patriot << '/' << barracks << '/' << flatbed << std::dec;
        // Pinned Beta and retail HANDLING.CFG differ on these three rows.
        return patriot == (expected ? 0x4003u : 0x4103u) &&
            barracks == (expected ? 0x6026u : 0x6022u) && flatbed == (expected ? 0x2026u : 0x2022u);
    });
    auto atlas = [](const char* name) {
        const int slot = CTxdStore::FindTxdSlot(name);
        return slot < 0 ? nullptr : CTxdStore::GetSlot(slot)->texDict;
    };
    auto* hud = atlas("hud");
    auto* fonts = atlas("fonts");
    bool first = true;
    cycle(ModData::MenuOwner("interface").c_str(), [&](bool expected) {
        bool weapons, pager;
        if (!InterfaceParts(weapons, pager)) return false;
        auto* nextHud = atlas("hud");
        auto* nextFonts = atlas("fonts");
        const bool changed = first || (nextHud != hud && (!pager || nextFonts != fonts));
        first = false;
        hud = nextHud;
        fonts = nextFonts;
        return hud && (!pager || fonts) && changed && BetaPager() == (pager && expected) &&
            BetaWeaponHud() == (weapons && expected);
    });
    if (!ok) {log << "FAIL initial switches" << std::endl;return false;}
    }
    // A saved preference alone is insufficient. Verify the live reader in both directions.
    for (auto& entry : mods) {
        if (std::find(exercised.begin(), exercised.end(), entry.id) != exercised.end()) continue;
        const bool original = entry.enabled;
#ifdef INTEGRATED_BETA
        if (BetaLive::supported(entry.id)) {
            static unsigned prior;
            static bool restoring, startEnabled, armed, checkRestored;
            static unsigned draws;
            const bool ao=entry.id==CollectionFeatures::FeatureOwner("BetaAmbientOcclusion");
            const bool filter=entry.id==CollectionFeatures::FeatureOwner("ColourFilter");
            const bool visuallyTested=ao || filter;
            const bool preview=entry.id==CollectionFeatures::FeatureOwner("FixtureGlows") || entry.id==ModData::MenuOwner("weather").c_str() ||
                               entry.id==CollectionFeatures::FeatureOwner("LightStreakSuppression") || entry.id==CollectionFeatures::FeatureOwner("HeadlightFlares");
            static unsigned settle;
            if(settle){--settle;liveVerificationPending=true;return true;}
            if(Enabled("BETA_EFFECTS_ONLY") && !visuallyTested && !BetaLive::visual(entry.id) &&
               entry.id!=ModData::MenuOwner("weather").c_str() && entry.id!=ModData::MenuOwner("world").c_str() && entry.id!=ModData::MenuOwner("weapons").c_str())continue;
            auto drawCount=[&](){return ao ? CollectionBetaAoFrames() : BetaColourFilterFrames();};
            auto capture=[&](const char* stage) {
                if(!visuallyTested && !preview)return true;
                const auto file=std::string("verify-")+entry.id+"-"+stage+".ppm";
                return BetaLiveCapture(file.c_str());
            };
            if(checkRestored){
                const bool valid=capture("restored") && (!visuallyTested || (drawCount()!=draws)==entry.enabled);
                log << (visuallyTested?" rendered=":" captured=") << valid << (valid?" PASS":" FAIL") << std::endl;
                checkRestored=false;
                exercised.emplace_back(entry.id);
                return valid;
            }
            auto observed=[&]() {
                if(BetaLive::modelChange(entry.id))return BetaLive::modelChangeMatches(entry.id,entry.enabled);
                if(entry.id==ModData::MenuOwner("city").c_str())return BetaLive::cityMatches(entry.enabled);
                if(entry.id==ModData::MenuOwner("paramedic").c_str() || entry.id==ModData::MenuOwner("script-hud").c_str() || entry.id==ModData::MenuOwner("mode").c_str())
                    return BetaLiveScriptPending() || BetaLiveScriptReady();
                if(entry.id==ModData::MenuOwner("jobs").c_str())return CollectionFeatures::DarkelRequested()==entry.enabled;
                if(entry.id==ModData::MenuOwner("loading").c_str())return CollectionFeatures::BetaLoading()==entry.enabled;
                if(BetaLive::visual(entry.id))return BetaVisualMatches(entry.id.c_str(),entry.enabled);
                if(ao)return BetaAmbientOcclusion()==entry.enabled;
                if(entry.id==ModData::MenuOwner("weather").c_str())return betaWorldTimeRead;
                if(entry.id==ModData::MenuOwner("world").c_str())return betaWorldTimeRead && betaWorldWaterRead;
                if(entry.id==ModData::MenuOwner("audio").c_str() || entry.id==ModData::MenuOwner("sounds").c_str())
                    return BetaLiveAudioMatches(entry.id,entry.enabled);
                if(entry.id==ModData::MenuOwner("animations").c_str())return BetaLiveAnimationMatches(entry.enabled);
                return BetaStream::edits>0 || BetaStream::collisions>0 || BetaStream::placements>0;
            };
            // Exercise a rendered frame between each change and its reversal.
            liveVerificationPending=true;
            if(!restoring) {
                if(!capture("initial"))return false;
                draws=drawCount();
                prior=BetaLive::transactions;
                startEnabled=original;
                log << entry.id << " initial=" << original << std::flush;
                bool next=toggle(entry);
                armed=entry.id==ModData::MenuOwner("mode").c_str() && BetaLiveScriptPending();
                next &= (armed || entry.applied==!original) && BetaLive::transactions==prior+1 &&
                         BetaLive::observed==entry.id && observed();
                log << " toggled=" << next << " streams=" << BetaStream::edits << " instances=" << BetaStream::placements
                    << " col=" << BetaStream::collisions << std::flush;
                if(!next){log << " FAIL" << std::endl;return false;}
                restoring=true;
                if(preview) settle=6;
                return true;
            }
            if((visuallyTested || preview) && (!capture("changed") || (visuallyTested && (drawCount()!=draws)!=entry.enabled))){
                log << " render FAIL" << std::endl;
                return false;
            }
            draws=drawCount();
            const bool back=toggle(entry) && entry.enabled==startEnabled && entry.applied==startEnabled &&
                          BetaLive::transactions==prior+2 && BetaLive::observed==entry.id &&
                          !BetaLiveScriptPending() && observed();
            log << " restored=" << back << (armed?" NEW_GAME":"");
            restoring=false;
            if(back && (visuallyTested || preview)){checkRestored=true;if(preview) settle=6;return true;}
            log << (back?" PASS":" FAIL") << std::endl;
            exercised.emplace_back(entry.id);
            return back;
        }
#endif
        log << entry.id << " FAIL unobserved switch" << std::endl;
        return false;
    }
    liveVerificationPending=false;
    if (!Enabled("BETA_EFFECTS_ONLY") && exercised.size() != mods.size()) ok = false;
    log << (ok ? "PASS" : "FAIL");
    log << std::endl;
    return ok && bool(log);
}
#endif

// The campaign settings page reads the same catalog through Mod Loader.
int CollectionModMenu::ListIndex(unsigned row)
{
    if (profile.root.empty()) return int(row);
#ifdef RNC_BETA_PACKS
    if (BetaPacks::active) return row < BetaPacks::fullOrder.size() ? BetaPacks::fullOrder[row] : -1;
#endif
    return row < listOrder.size() ? CatalogIndex(int(row)) : -1;
}
#endif

bool CollectionModMenu::Scroll(int screen)
{
    if (modifications == MENUPAGE_NONE) return false;
    if (screen != modifications) {
#ifndef COLLECTION_MENU_VICE
        dragging = false;
#endif
        if (screen == configuration) firstMod = 0;
        return false;
    }
    auto* pad = CPad::GetPad(0);
    auto& search = modSearch;
    static uint32 lastInput;
    const auto now = CTimer::GetTimeInMillisecondsPauseMode();
    if (now - lastInput > 2000) search.clear();
    bool changed = false;
    if (pad->GetBackspaceJustDown() && !search.empty()) { search.pop_back(); changed = true; }
    for (int c = ' '; c <= 'Z'; ++c) {
        if ((c == ' ' || (c >= '0' && c <= '9') || c >= 'A') &&
            pad->GetCharJustDown(c) && search.size() < 80) {
            search += char(std::tolower(c)); changed = true;
        }
    }
    if (changed) {
        lastInput = now;
        const int row = menuApi->find(entries.data(), int(listOrder.size()), listOrder.data(), search.c_str());
        if (row >= 0) {
            firstMod = ModOffset(row);
            FrontEndMenuManager.m_nCurrOption = row - firstMod;
        }
    }
#ifndef COLLECTION_MENU_VICE
    ListInput(changed);
    // The catalog owns its viewport. Do not scroll the native menu behind it
    // or interpret the same wheel tick as a priority adjustment.
    return dragging || pad->GetMouseWheelUp() || pad->GetMouseWheelDown() ||
           pad->GetPageUpJustDown() || pad->GetPageDownJustDown();
#else
    if (listOrder.size() <= visibleMods) return false;
    if (pad->GetMouseWheelUpJustDown())
        firstMod = ModOffset(firstMod - 1);
    if (pad->GetMouseWheelDownJustDown())
        firstMod = ModOffset(firstMod + 1);
    return false;
#endif
}

#ifdef COLLECTION_MENU_VICE
const char* CollectionModMenu::SkinBitmap(const char* name,bool generic)
{
    if(!name)return nullptr;
    auto& packs=SkinBitmaps();
    const auto key=BitmapPacks::Key(generic ? "models/generic/player.bmp" : std::string("skins/")+name);
    const auto it=packs.layers.find(key);
    if(it==packs.layers.end())return nullptr;
    for(auto layer=it->second.rbegin();layer!=it->second.rend();++layer)
        if(layer->id.empty() || packs.enabled.at(layer->id))return layer->file.c_str();
    return nullptr;
}
#endif

#ifndef COLLECTION_MENU_VICE
const char* CollectionModMenu::StreamFile(const char* model,bool texture)
{
#ifdef INTEGRATED_BETA
    if(const char* overrideFile=BetaStream::find(model,texture))return overrideFile;
#endif
    const auto& packs=StreamedModels();
    if(!model || packs.files.empty())return nullptr;
    std::string key=model;
    std::transform(key.begin(),key.end(),key.begin(),[](unsigned char c){return char(std::tolower(c));});
    const auto it=packs.files.find(key+(texture?".txd":".dff"));
    return it!=packs.files.end() && packs.enabled.at(it->second.first) ? it->second.second.c_str() : nullptr;
}
#endif

// A scene must finish with the same matching actor, head and animation rig.
static std::map<std::string,bool> sceneOwners;
void CollectionModMenu::SelectSceneAssets(bool begin)
{
    sceneOwners.clear();
    if (!begin) return;
    const auto& enabled = SkinSwitches().enabled;
    for (const auto& row : ModData::Rows("groups")) {
        if (row.size()!=2 || row[0]!="scene-owner") continue;
        const auto match = enabled.find(row[1]);
        if (match != enabled.end()) sceneOwners.emplace(*match);
    }
}

// Return -1 for an unknown owner so standalone installs retain loader priorities.
extern "C" __declspec(dllexport) int Re3CollectionOptionalState(const char* id) noexcept
{
    try {
        // Parent appearance folders can contain multiple independently switched
        // characters. Their existing per-file reader owns that decision.
        if (id && !strcmp(id,CollectionFeatures::FeatureOwner("DarkelActive")) && SkinSwitches().enabled.count(id)) return int(CollectionFeatures::DarkelActive());
        if (id) {
            const auto scene = sceneOwners.find(id);
            if (scene != sceneOwners.end()) return int(scene->second);
        }
        if (!id || ResourceAction("service", id).empty()) return -1;
        const auto& states = SkinSwitches().enabled;
        const auto match = id ? states.find(id) : states.end();
        return match == states.end() ? -1 : int(match->second);
    } catch (...) { return -1; }
}

bool CollectionModMenu::AppearanceFileEnabled(const char* path)
{
    const auto& switches = SkinSwitches();
    if (switches.owners.empty()) return true;
    const auto owner = switches.owners.find(std::filesystem::path(path).lexically_normal());
    if (owner != switches.owners.end()) {
        const auto scene = sceneOwners.find(owner->second);
        if (scene != sceneOwners.end()) return scene->second;
    }
    return owner == switches.owners.end() || switches.enabled.at(owner->second);
}

const char* CollectionGenericFile(bool wheels,const char* name)
{
    static std::string path;
    if(profile.root.empty())return nullptr;
#ifdef INTEGRATED_BETA
    // The linked editions mount a composed weapon clump. Ignore stale
    // whole-Alpha switch files left in the cache by other installations.
    if(!wheels && CollectionFeatures::LinkedBeta() && !strcmp(name,"weapons.dff"))return nullptr;
#endif
    const auto& provider = ModData::ResourceBinding(wheels?"wheels-archive":"weapons-archive");
    if (provider.empty()) return nullptr;
    auto file=std::filesystem::path(profile.root)/"collection-live"/provider/
              (CollectionFeatures::GenericPack(wheels)?"on":"off")/name;
    if(!std::filesystem::is_regular_file(file))return nullptr;
    path=file.string();
    return path.c_str();
}

void CollectionModMenu::ChangeMark(const char* name, bool enabled)
{
    for (auto& m : mods) if (m.name == name) {
        m.enabled = enabled;
        ApplyMenuChange(m);
        break;
    }
}

const char* CollectionModMenu::DependencyHint(const char* name)
{
    static std::string message;
    for (const auto& m : mods) if (m.name == name) {
        if (!m.enabled) {
            for (const auto& other : mods) if (other.enabled && profile.Missing(other) == &m) {
                message = other.name + " " + ModData::Caption("dependent");
                return message.c_str();
            }

        }
        else if (const auto* need = profile.Missing(m)) {
            message = ModData::Caption("requires") + " " + need->name;
            return message.c_str();
        }
#ifdef INTEGRATED_BETA
        if(RequiresDepthTexture(m.id) &&
           FrontEndMenuManager.m_nPrefsMSAALevel) return ModData::Caption("msaa").c_str();
        if(m.id==CollectionFeatures::FeatureOwner("BetaAmbientOcclusion") && !CollectionBetaAoSupported())return ModData::Caption("depth").c_str();
        if(m.id==ModData::MenuOwner("mode").c_str() && BetaLiveScriptPending())return ModData::Caption("pending").c_str();
#endif
#ifndef INTEGRATED_BETA
        if (m.priority != m.initialPriority) return ModData::Caption("priority").c_str();
        if (m.enabled != m.applied)
            return m.id == ModData::MenuOwner("world-city") ? ModData::Caption("city").c_str() : ModData::Caption("restart").c_str();
#else
        if (m.enabled != m.applied) return ModData::Caption("failed").c_str();
#endif
        return ModData::Caption("idle").c_str();
    }
    return "";
}

void CollectionModMenu::DrawMarks(const char* key, const wchar* label, float x, float y)
{
#ifdef INTEGRATED_BETA
    // An incompatible mission has its own new-game confirmation.
    return;
#else
    if (!key || std::strncmp(key, "ML_FMY", 6) || !label) return;
    auto match = std::find_if(mods.begin(), mods.end(), [&](const auto& m) {
        size_t i = 0;
        while (label[i] && i < m.name.size() && label[i] == static_cast<unsigned char>(m.name[i])) ++i;
        return !label[i] && i == m.name.size();
    });
    if (match == mods.end() || match->enabled == match->applied) return;
    // Draw the restart arrow directly so it works with every font pack.
    static constexpr unsigned glyph[] = {57,69,67,15,64,34,28};
    float unit = float(std::max(1, int(SCREEN_HEIGHT / 400.0f + 0.5f)));
    unit = std::min(unit, (x - 1.0f) / 9.0f);
    if (unit <= 0) return;
    x -= 9 * unit;
    const auto color = CRGBA(230,230,226,230);
    for (int row = 0; row < 7; ++row)
        for (int col = 0; col < 7; ++col)
            if (glyph[row] & (1u << (6 - col)))
                CSprite2d::DrawRect(CRect(x + col*unit, y + row*unit, x + (col+1)*unit, y + (row+1)*unit), color);
#endif
}

bool CollectionModMenu::IsOffRow(int screen, const char* key)
{
    if (screen != modifications || !key) return false;
    for (int i = 0; i < ModRows(); ++i)
        if (std::strcmp(key, ModKey(i)) == 0) return !mods[CatalogIndex(firstMod + i)].enabled;
    return false;
}

wchar* CollectionModMenu::Text(const char* key)
{
    if (!key || std::strncmp(key, "ML_", 3) != 0) return nullptr;
    static wchar value[128];
#ifndef COLLECTION_MENU_VICE
    const auto& caption=ModData::Caption(key);
    if(!caption.empty())return Widen(caption,value);
    // Keep the option label intact while the right column is resolved.
    static wchar right[128];
    if (std::strncmp(key, "ML_X", 4) == 0) return Widen(std::string(key + 4) + "%", right);
    if (key[3] >= '0' && key[3] <= '9') return Widen(key + 3, right);
#endif
    if (configuration == MENUPAGE_NONE) return nullptr;
#ifdef RNC_BETA_PACKS
    if (BetaPacks::active) {
        for (size_t i=0; i<BetaPacks::catalog.groups.size(); ++i)
            if (!std::strcmp(key,BetaPacks::keys[i])) return Widen(BetaPacks::catalog.groups[i].title.c_str(),value);
        if (!std::strcmp(key,"ML_PACK")) return Widen(BetaPacks::catalog.title,value);
    }
#endif
    if (auto* label = menuApi->label(key)) return Widen(label, value);
    if (std::strcmp(key, "ML_FYHH") == 0 && !mods.empty()) return Widen(MenuName(selectedMod), value);
    if (std::strcmp(key, "ML_APLY") == 0 && !mods.empty())
        return Widen(DependencyHint(mods[selectedMod].name.c_str()), value);
    for (int i = 0; i < ModRows(); ++i)
        if (std::strcmp(key, ModKey(i)) == 0) return Widen(MenuName(CatalogIndex(firstMod + i)), value);
    return nullptr;
}
#else
const char* CollectionModMenu::SkinBitmap(const char*,bool) { return nullptr; }
const char* CollectionModMenu::StreamFile(const char*,bool) { return nullptr; }
void CollectionModMenu::SelectSceneAssets(bool) {}
bool CollectionModMenu::AppearanceFileEnabled(const char*) { return true; }
void CollectionModMenu::Install() {}
bool CollectionModMenu::Scroll(int) { return false; }
void CollectionModMenu::DrawMarks(const char*, const wchar*, float, float) {}
void CollectionModMenu::ChangeMark(const char*, bool) {}
const char* CollectionModMenu::DependencyHint(const char*) { return ""; }
bool CollectionModMenu::IsOffRow(int, const char*) { return false; }
wchar* CollectionModMenu::Text(const char*) { return nullptr; }
#endif

#if defined(INTEGRATED_BETA) && defined(CUSTOM_FRONTEND_OPTIONS)
// Run while regular missions are active inside the linked Demo profile.
#ifdef RNC_QA
bool BetaVerifyRegularMods()
{
    std::ofstream log("regular-mods.txt",std::ios::trunc);
    extern bool CollectionVerifying();
    if (!CollectionVerifying() || !CollectionFeatures::Enabled("BETA_LIVE_NEWGAME_CHECK") ||
        CollectionFeatures::IiiBeta() || !CollectionFeatures::LinkedBeta()) return false;
    for (const char* id : {ModData::MenuOwner("audio").c_str(),ModData::MenuOwner("sounds").c_str(),ModData::MenuOwner("animations").c_str()}) {
        log << id << std::flush;
        const auto it = std::find_if(mods.begin(),mods.end(),[&](const auto& m){return m.id==id;});
        if(it==mods.end() || it->enabled!=it->applied)return false;
        const int previous=selectedMod;
        const bool start=it->enabled;
        for(bool wanted : {!start,start}){
            selectedMod=int(it-mods.begin());
            ToggleMod(FEOPTION_ACTION_SELECT);
            selectedMod=previous;
            log << " wanted=" << wanted << " selected=" << it->enabled << " applied=" << it->applied << std::flush;
            if(it->enabled!=wanted || it->applied!=wanted ||
               !(it->id==ModData::MenuOwner("animations").c_str() ? BetaLiveAnimationMatches(wanted) :
                                                    BetaLiveAudioMatches(it->id,wanted)))return false;
        }
        log << " PASS" << std::endl;
    }
    return true;
}
#endif

// A script switch is applied only once the new VM has consumed its own tables.
// The optional verifier uses this same menu toggle, with no keyboard input.
bool BetaLiveMenuScript(bool toggle, bool expectedDemo)
{
    for (auto& entry : mods) if (entry.id == ModData::MenuOwner("mode").c_str()) {
#ifdef RNC_QA
        if (toggle) {
            extern bool CollectionVerifying();
            if (!CollectionVerifying() || !CollectionFeatures::Enabled("BETA_LIVE_NEWGAME_CHECK") ||
                entry.enabled == expectedDemo || entry.applied != entry.enabled || BetaLiveScriptPending())
                return false;
            const int previous = selectedMod;
            selectedMod = int(&entry - mods.data());
            ToggleMod(FEOPTION_ACTION_SELECT);
            selectedMod = previous;
            return entry.enabled == expectedDemo && entry.applied != expectedDemo && BetaLiveScriptPending();
        }
#endif

        if (entry.enabled != expectedDemo || !BetaLiveScriptReady()) return false;
        entry.applied = entry.enabled;
        return true;
    }
    return false;
}
#endif
