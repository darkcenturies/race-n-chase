// Reuse the registered controls, including each provider's callbacks and INI
// keys. Run after optional graphics and Mod Loader rows have been inserted.
#include <cstdlib>
#include <cstring>

namespace BetaExtras {
using Page = CMenuScreenCustom;
using Row = Page::CMenuEntry;
constexpr int hub = MENUPAGE_ENHANCEMENTS;
// The first five slots after UNK belong to the optional menu providers.
constexpr int gameplay = MENUPAGE_UNK + 6, cinema = gameplay + 1, advanced = cinema + 1;
static_assert(advanced < MENUPAGES, "Reserve space for Extras");

static int Count(const Page& page)
{
    int n = 0;
    while (n < NUM_MENUROWS && page.m_aEntries[n].m_Action != MENUACTION_NOTHING) ++n;
    return n;
}

static Page MakePage(const char* key, int parent, CCustomScreenLayout* layout = nullptr)
{
    Page result = {};
    strcpy(result.m_ScreenName, key);
    result.m_PreviousPage[0] = result.m_PreviousPage[1] = parent;
    result.layout = layout;
    return result;
}

// Build on copies. A custom menu with incompatible rows must keep its old
// navigation intact, even if it runs out of space partway through.
struct Layout {
    bool valid = true;

    void Add(Page& page, Row row, int index = -1)
    {
        int n = Count(page);
        if (index < 0) index = n;
        if (index > n || n == NUM_MENUROWS) { valid = false; return; }
        for (int i = n; i > index; --i) page.m_aEntries[i] = page.m_aEntries[i-1];
        page.m_aEntries[index] = row;
    }

    void Link(Page& page, const char* key, int target)
    {
        Row row = {};
        row.m_Action = MENUACTION_CHANGEMENU;
        strcpy(row.m_EntryName, key);
        row.m_SaveSlot = SAVESLOT_NONE;
        row.m_TargetMenu = target;
        Add(page, row);
    }

    bool Move(Page& from, const char* key, Page& to, int index = -1)
    {
        const int n = Count(from);
        for (int i = 0; i < n; ++i) {
            if (strcmp(from.m_aEntries[i].m_EntryName, key)) continue;
            Add(to, from.m_aEntries[i], index);
            for (; i+1 < n; ++i) from.m_aEntries[i] = from.m_aEntries[i+1];
            from.m_aEntries[n-1] = {};
            return true;
        }
        return false;
    }
};

static CCFODynamic* ResetButton(Page& page)
{
    for (auto& row : page.m_aEntries)
        if (row.m_Action == MENUACTION_CFO_DYNAMIC && !strcmp(row.m_EntryName, "FET_DEF"))
            return row.m_CFODynamic;
    return nullptr;
}

static void Install(int id, const Page& page)
{
    aScreens[id] = page;
    for (const auto& row : page.m_aEntries) {
        if (row.m_Action != MENUACTION_CHANGEMENU || row.m_TargetMenu <= MENUPAGE_NONE ||
            row.m_TargetMenu >= MENUPAGES) continue;
        auto& parent = aScreens[row.m_TargetMenu].m_PreviousPage;
        parent[0] = parent[1] = id;
    }
}
}

void RncArrangeExtras()
{
#if defined(GRAPHICS_MENU_OPTIONS) && defined(INTEGRATED_BETA)
    using namespace BetaExtras;
    const char* release = std::getenv("GTA_COLLECTION_RELEASE");
    if (!release || !*release) return;
    for (int id : {hub, gameplay, cinema, advanced})
        if (Count(aScreens[id])) return;

    Page options = aScreens[MENUPAGE_OPTIONS], display = aScreens[MENUPAGE_DISPLAY_SETTINGS];
    Page graphics = aScreens[MENUPAGE_GRAPHICS_SETTINGS], controls = aScreens[MENUPAGE_CONTROLLER_PC];
    auto* resetDisplay = ResetButton(display);
    auto* resetGraphics = ResetButton(graphics);
    if (!resetDisplay || !resetGraphics) return;

    Page extras = MakePage("ML_EXTR", MENUPAGE_OPTIONS);
    Page world = MakePage("ML_CITY", hub, graphics.layout);
    Page movies = MakePage("ML_FILM", hub, graphics.layout);
    Page input = MakePage("ML_CTRL", hub);
    Layout menu;
    if (!menu.Move(options, "FET_GFX", extras)) return;
    menu.Link(extras, "ML_CITY", gameplay);
    menu.Link(extras, "ML_FILM", cinema);
    menu.Link(extras, "ML_CTRL", advanced);
    menu.Move(options, "ML_FEO", extras);
    if (!menu.Move(options, "FEDS_TB", extras)) return;
    menu.Link(options, "ML_EXTR", hub);
    menu.Link(options, "FEDS_TB", MENUPAGE_NONE);

    for (auto key : {"FEM_PED","FEM_CAR","FM_PSPD","FM_VSPD","FM_SKYL","ML_FOV","FED_GPS","ML_LOCK"})
        menu.Move(display, key, world);
    for (auto key : {"ML_BLUR","ML_RATE","ML_SUB","FEM_CSB","FM_CBLR","FM_CSTP"})
        menu.Move(display, key, movies);
    for (auto key : {"FET_AGS","FET_AGC","FEC_JOD","FEC_FPC"})
        menu.Move(controls, key, input);
    for (auto page : {&world, &movies, &input}) {
        if (!Count(*page)) return;
        menu.Link(*page, "FEDS_TB", MENUPAGE_NONE);
    }

    // Keep retail Display order. The current renderer exposes Motion Blur
    // in the position where the original PC menu offered Trails.
    int at = 0;
    while (at < Count(display) && strcmp(display.m_aEntries[at].m_EntryName, "FED_SUB")) ++at;
    if (at == Count(display)) return;
    for (auto key : {"FEM_VSC","FEM_FRM","FED_MBL","FED_TRA"})
        if (menu.Move(graphics, key, display, at)) ++at;
    ++at;
    for (auto key : {"FED_WIS","FED_RES"})
        if (menu.Move(graphics, key, display, at)) ++at;
    if (!menu.valid) return;

    aScreens[MENUPAGE_OPTIONS] = options;
    aScreens[MENUPAGE_DISPLAY_SETTINGS] = display;
    aScreens[MENUPAGE_GRAPHICS_SETTINGS] = graphics;
    aScreens[MENUPAGE_CONTROLLER_PC] = controls;
    Install(hub, extras);
    Install(gameplay, world);
    Install(cinema, movies);
    Install(advanced, input);
    resetDisplay->buttonPressFunc = RncRestoreDisplay;
    resetGraphics->buttonPressFunc = RncRestoreGraphics;
#endif
}
