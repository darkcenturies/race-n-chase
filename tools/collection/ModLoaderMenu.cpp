#include "ModLoaderMenu.h"
#include "SettingsService.h"
#include <cstring>
#include <initializer_list>

namespace {
using namespace ModMenu;
using Row = Re3SettingsRow;
constexpr Row Choice(uint32_t id, const char* key, const char* label, float max, float initial, const char* help = nullptr)
{
    return {sizeof(Row), RE3_SETTING_CHOICE, id, 0, 0, 0, key, label, help, 0, max, 1, initial};
}
constexpr Row Link(uint32_t target, const char* key, const char* label)
{
    return {sizeof(Row), RE3_SETTING_LINK, 0, target, 0, 0, key, label, nullptr, 0, 0, 0, 0};
}
#define C(id, ...) Choice(RE3_SETTING_##id, __VA_ARGS__)
#include "ModConfigurationRows.inc"
#undef C

const char* ModKey(int slot)
{
    static const char* keys[16] = {
        "ML_FMY1","ML_FMY2","ML_FMY3","ML_FMY4","ML_FMY5","ML_FMY6","ML_FMY7","ML_FMY8","ML_FMY9",
        "ML_FMYA","ML_FMYB","ML_FMYC","ML_FMYD","ML_FMYE","ML_FMYF","ML_FMYG"};
    return keys[slot];
}

void Populate(Register add, int count, int visible, int pages)
{
    for (int i : {0, 2, 3, 4}) add(Configuration, Config, i, modLoader[i].key);
    add(Configuration, Refresh, 0, modLoader[5].key);
    add(Configuration, Config, 5, modLoader[6].key);
    add(Configuration, List, 0, modLoader[7].key);
    add(Configuration, Back, 0, modLoader[8].key);
    for (int i = 0; i < count && i < visible; ++i)
        add(Modifications, Entry, i, ModKey(i));
    if (pages && count > visible) {
        add(Modifications, Previous, 0, "ML_PREV");
        add(Modifications, Next, 0, "ML_NEXT");
    }
    add(Modifications, Back, 0, modList[9].key);
    add(Detail, Toggle, 0, modDetail[0].key);
    add(Detail, Priority, 0, modDetail[1].key);
    add(Detail, Hint, 0, "ML_APLY");
    add(Detail, Back, 0, modDetail[2].key);
}

// Stable within each group. Every compatible entry appears exactly once.
void Order(const Item* items, int count, int* indices, int* on, int* waiting)
{
    int n = 0;
    for (int group = 0; group < 3; ++group) {
        for (int i = 0; i < count; ++i) {
            const int state = !items[i].enabled ? 2 : items[i].waiting ? 1 : 0;
            if (state == group) indices[n++] = i;
        }
        if (group == 0) *on = n;
        if (group == 1) *waiting = n - *on;
    }
}

int Find(const Item* items, int count, const int* indices, const char* search)
{
    const auto length = std::strlen(search);
    for (int i = 0; i < count; ++i)
        for (auto p = items[indices[i]].name; *p; ++p)
            if (!_strnicmp(p, search, length)) return i;
    return -1;
}

const char* Alternative(const char* id)
{
    static const char* pairs[][2] = {
        {"loose-vehicle-b22785ceebca5a251b1f", "e3-orange-radar"},
        {"loose-vehicle-8cb4826603cf7797e970", "e3-red-dyablo"},
        {"pack-beta-peds", "pack-beta-early-peds"}
    };
    for (const auto& pair : pairs) {
        if (!std::strcmp(id, pair[0])) return pair[1];
        if (!std::strcmp(id, pair[1])) return pair[0];
    }
    return nullptr;
}

const char* Label(const char* key)
{
    for (const auto& row : modLoader)
        if (!std::strcmp(key, row.key)) return row.label;
    if (!std::strcmp(key, modLink[0].key) || !std::strcmp(key, "ML_F0HH")) return modLink[0].label;
    if (!std::strcmp(key, "ML_FMHH")) return modLoader[7].label;
    if (!std::strcmp(key, modDetail[0].key)) return modDetail[0].label;
    if (!std::strcmp(key, modDetail[1].key)) return modDetail[1].label;
    if (!std::strcmp(key, "ML_PREV")) return "Previous modifications";
    if (!std::strcmp(key, "ML_NEXT")) return "Next modifications";
    return nullptr;
}
}

extern "C" __declspec(dllexport) const ModMenu::Api* GetModLoaderMenu(uint32_t requested)
{
    static const ModMenu::Api api{sizeof(ModMenu::Api), ModKey, Populate, Order, Find, Alternative, Label};
    return requested == ModMenu::version ? &api : nullptr;
}
