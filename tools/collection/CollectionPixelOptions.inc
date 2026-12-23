// IDs and ranges are the re3 PixelService v1 controls. The renderer owns the
// current values, including cloud quality for the currently selected style.
namespace PixelOptions {
int screen = MENUPAGE_NONE;

const Re3PixelService* Service()
{
    const auto* host = Re3GetModApi(RE3_MOD_API_VERSION);
    const auto* api = host && host->service ?
        static_cast<const Re3PixelService*>(host->service("gta2k-pixelgfx", 1)) : nullptr;
    return api && api->version == 1 && api->size >= offsetof(Re3PixelService, surface) &&
           api->setting && api->set_setting ? api : nullptr;
}

struct Option {
    unsigned id;
    const char* key;
    const char* label;
    float low, high, step;
};
constexpr Option options[] = {
    {0,  "ML_PXE", "PixelGFX",        0, 1, 1},
    {5,  "ML_PXS", "Sun shadows",     0, 1, 1},
    {9,  "ML_PXW", "Shadow strength", 0, 1, .05f},
    {14, "ML_PXF", "Shadow softness", 0, 4, .1f},
    {1,  "ML_PXK", "Sky",             0, 1, 1},
    {12, "ML_PXG", "Sun glow",        0, 4, .05f},
    {2,  "ML_PXC", "Clouds",          0, 1, 1},
    {6,  "ML_PXT", "Cloud style",     0, 2, 1},
    {7,  "ML_PXQ", "Cloud quality",   0, 2, 1},
    {3,  "ML_PXH", "Height fog",      0, 1, 1},
    {13, "ML_PXD", "Fog density",     0, 8, .1f},
    {4,  "ML_PXB", "Bloom",           0, 1, 1},
    {8,  "ML_PXI", "Bloom strength",  0, 4, .05f},
    {10, "ML_PXA", "Bloom threshold", 0, 1, .05f},
    {11, "ML_PXR", "Bloom radius",    .25f, 4, .05f}
};

template<int Index> wchar* Draw(bool* disabled, bool)
{
    static wchar text[128];
    const auto* api = Service();
    const auto& option = options[Index];
    if (!api || (option.id && !api->setting(api->user, 0))) {
        if (disabled) *disabled = true;
        return Widen(api ? "-" : "Unavailable", text);
    }
    const float value = api->setting(api->user, option.id);
    if (!option.id && !value && FrontEndMenuManager.m_nPrefsMSAALevel) {
        if (disabled) *disabled = true;
        return Widen("Disable MSAA", text);
    }
    if (option.id <= 5) return TheText.Get(value ? "FEM_ON" : "FEM_OFF");
    if (option.id == 6 || option.id == 7) {
        const char* styles[] = {"Painted", "SA", "Volumetric"};
        const char* quality[] = {"Low", "Medium", "High"};
        return Widen((option.id == 6 ? styles : quality)[std::clamp(int(value), 0, 2)], text);
    }
    char number[32];
    if (option.id == 9) snprintf(number, sizeof(number), "%.0f%%", value * 100);
    else snprintf(number, sizeof(number), "%.2f", value);
    return Widen(number, text);
}

template<int Index> void Change(int8 action)
{
    if (action == FEOPTION_ACTION_FOCUSLOSS) return;
    const auto* api = Service();
    if (!api) return;
    const auto& option = options[Index];
    if (option.id == 0) {
        // Use the mod switch so both menus agree and activation survives restart.
        const auto it = std::find_if(mods.begin(), mods.end(), [](const auto& m){ return m.id == "pixelgfx"; });
        if (it == mods.end() || (!it->enabled && FrontEndMenuManager.m_nPrefsMSAALevel)) return;
        const int previous = selectedMod;
        selectedMod = int(it - mods.begin());
        ToggleMod(action);
        selectedMod = previous;
        return;
    }
    if (!api->setting(api->user, 0)) return;
    const float value = api->setting(api->user, option.id);
    float next = value + (action == FEOPTION_ACTION_LEFT ? -option.step : option.step);
    if (option.id <= 7) {
        if (next < option.low) next = option.high;
        if (next > option.high) next = option.low;
    } else {
        next = std::clamp(next, option.low, option.high);
    }
    if (next != value && api->set_setting(api->user, option.id, next))
        std::ofstream(std::filesystem::path(profile.root) / "collection-pixel-edited").put('1');
}

template<size_t Offset, size_t... I> void AddOptions(std::index_sequence<I...>)
{
    (AddAction(options[Offset+I].key, Draw<Offset+I>, Change<Offset+I>), ...);
}

void AddSunControls() { AddOptions<1>(std::make_index_sequence<3>{}); }

void Install()
{
    if (CollectionFeatures::Enabled("GTA_COLLECTION_NATIVE_GTA2000") ||
        std::none_of(mods.begin(), mods.end(), [](const auto& m){ return m.id == "pixelgfx"; })) return;
    static_assert(std::size(options) + 1 < NUM_MENUROWS, "Reserve Back and a terminating row");
    screen = AddScreen("ML_PX", MENUPAGE_GRAPHICS_SETTINGS, 16);
    aScreens[screen].layout->fontScaleY *= .90f;
    FrontendOptionSetCursor(MENUPAGE_GRAPHICS_SETTINGS, 0);
    AddLink("ML_PX", screen);
    FrontendOptionSetCursor(screen, 0);
    AddOptions<0>(std::make_index_sequence<1>{});
    if (!CollectionShadows::Active()) AddSunControls();
    AddOptions<4>(std::make_index_sequence<std::size(options) - 4>{});
    AddLink("FEDS_TB", MENUPAGE_GRAPHICS_SETTINGS);
}
}
