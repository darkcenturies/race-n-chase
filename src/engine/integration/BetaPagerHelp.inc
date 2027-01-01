#include "CollectionFeatures.h"
#include "ControllerConfig.h"
#include "ModData.h"
#include "Text.h"
#include "BetaPagerHelp.h"
#include <fstream>
#include <map>

namespace BetaPagerHelp {
static Message help;

static Text keyName(const Text& action)
{
    for (int i = 0; i < MAX_CONTROLLERACTIONS; ++i) {
        if (action != ControlsManager.m_aActionNames[i]) continue;
        wchar name[256] = {};
        ControlsManager.GetWideStringOfCommandKeys(i, name, 256, true);
        return Text(name);
    }
    return {};
}

static Text wording(const wchar* input)
{
    Text message(input);
#ifdef BIND_VEHICLE_FIREWEAPON
    // English.gxt uses the on-foot token in these vehicle prompts. American.gxt
    // uses the separate driving binding. Leave actual on-foot hints alone.
    const auto fire = ascii("~k~~PED_FIREWEAPON~");
    const auto pos = message.find(fire);
    if (pos != Text::npos) {
        for (const auto& row : ModData::Rows("interface")) {
            if (row.size() != 2 || row[0] != "vehicle-fire" || row[1].empty() ||
                row[1].size() > 8 || row[1].find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos ||
                input != TheText.Get(row[1].c_str())) continue;
            message.replace(pos, fire.size(), ascii("~k~~VEHICLE_FIREWEAPON~"));
            break;
        }
    }
#endif
    // Match exact English prompts only. Custom text and translations pass through.
    static const auto lines = [] {
        std::map<Text, Text> table;
        std::ifstream file("data/pagerhelp.dat");
        if (!file) if (const char* path = ModData::LivePath("pager-help", "on")) file.open(path);
        std::string line;
        while (std::getline(file, line)) {
            const auto tab = line.find('\t');
            if (tab == std::string::npos || tab == 0 || tab + 1 == line.size()) continue;
            table.emplace(ascii(line.substr(0, tab)), ascii(line.substr(tab + 1)));
        }
        return table;
    }();
    const auto it = lines.find(message);
    return it == lines.end() ? message : it->second;
}

bool route(const wchar* text, bool quick)
{
    if (!text || !*text) { help.clear(); return false; }
    if (!CollectionFeatures::BetaPagerHelpEnabled()) return false;
    help.set(format(wording(text), keyName), quick);
    return true;
}

void clear() { help.clear(); }

static bool display(bool busy)
{
    if (!CollectionFeatures::BetaPagerHelpEnabled()) { help.clear(); return false; }
    if (help.text.empty()) return false;
    if (busy || TheCamera.m_WideScreenOn || !CHud::m_Wants_To_Draw_Hud ||
        CHud::m_BigMessage[0][0] || CHud::m_BigMessage[2][0]) {
        help.interrupt();
        return false;
    }
    wchar frame[9] = {};
    if (!help.display(CTimer::GetTimeInMilliseconds(), frame)) return false;
    CHud::SetPagerMessage(frame);
    return true;
}
}
