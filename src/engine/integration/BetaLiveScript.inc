// Included from control/Script.cpp. Only mutate the main thread at a menu
// boundary. The mission window at SIZE_MAIN_SCRIPT is owned by its running job.
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <vector>
#include <string>
#include <cstring>
#include "Text.h"
#include "Gta3Stunts.h"
#include "ModData.h"
extern bool CollectionVerifying();
extern bool BetaSwitchDarkel(bool enabled);
extern bool BetaLiveMenuScript(bool toggle, bool expectedDemo);
extern void ChangeScreen(int screen, int option, bool fadeIn);

namespace BetaScript {
using Bytes = std::vector<uint8>;
namespace fs = std::filesystem;
static Bytes Read(const fs::path& path, size_t limit)
{
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    const auto n = in.tellg();
    if (!in || n <= 0 || size_t(n) > limit) return {};
    Bytes data(static_cast<size_t>(n));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(data.data()), std::streamsize(data.size()))) return {};
    return data;
}

static uint32 Dword(const uint8* p)
{
    uint32 value;
    std::memcpy(&value, p, sizeof(value));
    return value;
}

// A progression redirect is safe only when both surrounding instructions match.
static void AdvanceProgress(uint32& ip)
{
    struct Rule {
        unsigned entry, next, guard, award, from, to;
        Bytes before, after;
    };
    static const auto rules=[]() {
        std::vector<Rule> out;
        auto signature=[](const std::string& hex,Bytes& bytes) {
            if (hex.size()<16 || hex.size()>128 || hex.size()%2) return false;
            for (size_t i=0;i<hex.size();i+=2) {
                unsigned v;
                auto first=hex.data()+i;
                auto r=std::from_chars(first,first+2,v,16);
                if (r.ec!=std::errc{} || r.ptr!=first+2) return false;
                bytes.push_back(uint8(v));
            }
            return true;
        };
        for (const auto& row:ModData::Rows("missions")) {
            Rule r{};
            if (row.size()!=9 || row[0]!="progress" || !ModData::Parse(row[1],r.entry) ||
                !ModData::Parse(row[2],r.next) || !ModData::Parse(row[3],r.guard) ||
                !ModData::Parse(row[4],r.award) || !ModData::Parse(row[5],r.from) ||
                !signature(row[6],r.before) || !ModData::Parse(row[7],r.to) ||
                !signature(row[8],r.after) || r.guard<8 || r.guard%4 || r.award<8 || r.award%4 ||
                r.entry>=r.next || r.next>=SIZE_MAIN_SCRIPT || r.from>r.entry || r.to>r.next ||
                r.entry-r.from>=r.before.size() || r.next-r.to>=r.after.size()) continue;
            out.push_back(r);
        }
        return out;
    }();
    for (const auto& r:rules) {
        if (ip!=r.entry || !CollectionFeatures::StoryDarkel()) continue;
        const auto limit=CTheScripts::MainScriptSize;
        const int vars=CTheScripts::GetSizeOfVariableSpace();
        const auto* code=CTheScripts::ScriptSpace;
        if (limit>SIZE_MAIN_SCRIPT || vars<8 || unsigned(vars)>r.from ||
            r.guard>=unsigned(vars)-3 || r.award>=unsigned(vars)-4 ||
            r.from+r.before.size()>limit || r.to+r.after.size()>limit ||
            memcmp(code+r.from,r.before.data(),r.before.size()) ||
            memcmp(code+r.to,r.after.data(),r.after.size())) continue;
        auto* award=CTheScripts::GetPointerToScriptVariable(r.award);
        if (!*award && *CTheScripts::GetPointerToScriptVariable(r.guard)==1) {
            *award=1;
            ++CStats::ProgressMade;
            ip=r.next;
            return;
        }
    }
}

#include "LiveScriptFormat.inc"
}

// Retain the running edition rules while a different script is queued.
bool BetaSessionDemo(bool wanted)
{
    if (!BetaScript::pending.empty())
        if (const auto* live=BetaScript::RunningLayout()) return live->demo;
    return wanted;
}
bool BetaLiveScriptPending() { return !BetaScript::pending.empty(); }
bool BetaLiveScriptReady()
{
    using namespace BetaScript;
    if (!pending.empty() || current.empty() || !Compatible(current)) return false;
    const unsigned code = Format(current)->Code();
    return !std::memcmp(CTheScripts::ScriptSpace+code, current.data()+code, CTheScripts::MainScriptSize-code);
}

#ifdef RNC_QA
static unsigned betaScriptGeneration;
#endif

static void BetaLiveScriptStarted()
{
    Gta3Stunts::Apply(CTheScripts::ScriptSpace, CTheScripts::MainScriptSize);
    if (!BetaScript::current.empty())
        Gta3Stunts::Apply(BetaScript::current.data(), unsigned(BetaScript::current.size()));
#ifdef RNC_QA
    ++betaScriptGeneration;
#endif

    if (!CollectionFeatures::SessionPolicy("LiveMissionScript") && BetaLiveScriptReady())
        BetaLiveMenuScript(false, BetaScript::Demo(BetaScript::current));
}

#ifdef RNC_QA
// Hidden verification only. Wait for playable frames after each transition,
// assert the loaded script and modal state, then run the ordinary live tests.
// The return value is -1 on failure, 0 while running and 1 when complete.
int BetaLiveVerifyNewGame(unsigned long processId)
{
    if (!CollectionVerifying() || !CollectionFeatures::Enabled("BETA_LIVE_NEWGAME_CHECK") ||
        CollectionFeatures::SessionPolicy("LiveMissionScript")) return -1;
    static int step;
    static unsigned generation, frames;
    if (step == 3) return 1;
    if (++frames < 12) return 0;
    frames = 0;
    const bool demo = step != 1;
    const auto* live = BetaScript::RunningLayout();
    const bool valid = CTheScripts::pActiveScripts && live && live->demo == demo &&
        CollectionFeatures::IiiBeta() == demo &&
        !BetaLiveScriptPending() && (step == 0 || (generation != betaScriptGeneration && BetaLiveScriptReady()));
    std::ofstream out("newgame-smoke.txt", step ? std::ios::app : std::ios::trunc);
    if (!out) return -1;
    out << "pid=" << processId << " generation=" << betaScriptGeneration << " step=" << step
        << " main=" << CTheScripts::MainScriptSize << " missions=" << CTheScripts::NumberOfMissionScripts
        << " gameplay=" << int(valid) << std::endl;
    if (!valid) { out << "FAIL running script\n"; return -1; }
    if (step == 1) {
        extern bool BetaVerifyRegularMods();
        if (!BetaVerifyRegularMods()) { out << "FAIL regular mission switches\n"; return -1; }
        out << "regular_audio_sounds_animations=1\n";
    }
    if (step == 2) { out << "PASS\n"; ++step; return 1; }
    generation = betaScriptGeneration;
    if (!BetaLiveMenuScript(true, !demo) || CollectionFeatures::IiiBeta() != demo ||
        !BetaLiveScriptPending() || generation != betaScriptGeneration) {
        out << "FAIL arming new game\n";
        return -1;
    }
    out << "new_game_confirmed=1\n";
    ++step;
    auto& menu = FrontEndMenuManager;
    menu.m_bWantToLoad = false;
    menu.m_bFirstTime = false;
    menu.DoSettingsBeforeStartingAGame();
    return 0;
}
#endif

// Called only by the full new-game path, never by loading a save or a menu close.
void BetaLiveBeginGame()
{
    using namespace BetaScript;
    if (pending.empty()) return;
    current.swap(pending);
    pending.clear();
    activeText.swap(nextText);
    nextText.clear();
}

bool BetaLiveMissionBytes(int offset, uint8* destination)
{
    const auto& data = BetaScript::current;
    if (data.empty() || offset < 0 || size_t(offset) >= data.size()) return false;
    const auto remain = data.size()-size_t(offset);
    std::memset(destination, 0, SIZE_MISSION_SCRIPT);
    std::memcpy(destination, data.data()+offset, remain < SIZE_MISSION_SCRIPT ? remain : SIZE_MISSION_SCRIPT);
    return true;
}

wchar* BetaLiveTranslation(const char* key, wchar* original)
{
    const auto lang = unsigned(CMenuManager::m_PrefsLanguage);
    if (lang >= BetaScript::activeText.size() || !BetaScript::activeText[lang] || !key) return original;
    auto& table = *BetaScript::activeText[lang];
    const auto it = table.offsets.find(key);
    return it == table.offsets.end() ? nullptr : table.chars.data()+it->second;
}

bool BetaLiveScript(const char* root, const char* id, bool enabled)
{
    using namespace BetaScript;
    if (!root || !id) return false;
    try {
        const fs::path dir(root);
        std::string operation;
        for (const auto& row:ModData::Rows("scripts"))
            if (row.size()==3 && row[0]=="live" && row[1]==id) { operation=row[2]; break; }
        if (operation=="jobs") return BetaSwitchDarkel(enabled);
        Languages text;
        if (!Text(dir, text)) return false;
        if (operation=="text") {
            activeText.swap(text);
            return true;
        }
        if (operation!="script" && operation!="mode") return false;
        auto data = Read(dir/"data"/"main.scm", 1024*1024);
        if (!Valid(data)) return false;
        Gta3Stunts::Apply(data.data(), unsigned(data.size()));
        auto& menu = FrontEndMenuManager;
        if (!menu.m_bGameNotLoaded && !Compatible(data)) {
            if (operation!="mode" || Demo(data) != enabled) return false;
            pending.swap(data);
            nextText.swap(text);
            if (!CollectionVerifying() && menu.m_bMenuActive)
                ChangeScreen(MENUPAGE_NEW_GAME_RELOAD, 1, true); // Default to No.
            return true;
        }
        if (!menu.m_bGameNotLoaded) {
            // Fixed-size Story changes preserve global slots, object bindings,
            // return addresses, active script lists and the current mission.
            const unsigned start = Format(data)->Code();
            std::memcpy(CTheScripts::ScriptSpace+start, data.data()+start, CTheScripts::MainScriptSize-start);
        }
        current.swap(data);
        pending.clear();
        nextText.clear();
        activeText.swap(text);
        return true;
    } catch (...) { return false; }
}
