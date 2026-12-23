// Included by the native trainer adapter. All menu, state and drawing policy lives in the mod.
#include <filesystem>
namespace {
#ifdef VICE_CITY_TRAINER
struct Re3CampaignService;
const Re3CampaignService* TrainerCampaign() { return nullptr; }
#else
const Re3CampaignService* TrainerCampaign()
{
    const auto* api = Re3GetModApi(1);
    return api && api->service ? static_cast<const Re3CampaignService*>(api->service("gta2k-campaign", 1)) : nullptr;
}
#endif
HMODULE trainerLibrary = nullptr;
const Re3TrainerService* trainerService = nullptr;
bool trainerAttempted = false;
// Direct Beta selects the profile inside re3.exe, after global initialization.
// Read its setting on the first trainer call, then honour live menu changes.
bool& TrainerRequested()
{
    static bool requested = [] {
        const auto* enabled = _wgetenv(L"GTA_COLLECTION_TRAINER_ON");
        return enabled && wcscmp(enabled, L"1") == 0;
    }();
    return requested;
}
const Re3TrainerService* Service()
{
    if (!TrainerRequested()) return nullptr;
    if (trainerAttempted) return trainerService;
    trainerAttempted = true;
    const auto* path = _wgetenv(L"GTA_COLLECTION_TRAINER_MODULE");
    const auto* profile = _wgetenv(L"GTA_COLLECTION_TRAINER_PROFILE");
    if (!path || !profile || !std::filesystem::path(path).is_absolute()) return nullptr;
    trainerLibrary = LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!trainerLibrary) return nullptr;
    using Start = const Re3TrainerService* (*)(uint32_t, const wchar_t*, decltype(&TrainerCampaign));
    auto start = reinterpret_cast<Start>(GetProcAddress(trainerLibrary, "CollectionTrainerStart"));
    const auto* api = start ? start(1, profile, TrainerCampaign) : nullptr;
    if (api && api->version == 1 && api->size == sizeof(*api)) trainerService = api;
    else { FreeLibrary(trainerLibrary); trainerLibrary = nullptr; }
    return trainerService;
}
}
bool CollectionTrainerMatches(bool enabled)
{
    return TrainerRequested() == enabled && (Service() != nullptr) == enabled;
}
bool CollectionTrainerToggle(bool enabled)
{
    if (enabled && trainerService) return true;
    if (!enabled) {
        if (trainerService) Re3TrainerShutdown();
        trainerService = nullptr;
        if (trainerLibrary) FreeLibrary(trainerLibrary);
        trainerLibrary = nullptr;
    }
    TrainerRequested() = enabled;
    trainerAttempted = false;
    return !enabled || Service() != nullptr;
}
