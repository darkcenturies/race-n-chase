// Included in control/Script.cpp before CTheScripts::Init. The mission thread
// keeps its own return stack, death/arrest handling, timer, rewards and cleanup.
#include "Font.h"
#include "MusicManager.h"
#include "Radar.h"
#include "sampman.h"

namespace BetaDamMission {
static CRunningScript* owner;
static int32 marker = -1, target = -1;
static wchar objective[80];

static void ClearTarget()
{
    if (marker != -1) CRadar::ClearBlip(marker);
    marker = target = -1;
}

static void Reset()
{
    if (!owner) return;
    ClearTarget();
    CMessages::ClearThisPrint(objective);
    BetaDamScene::Reset();
    owner = nullptr;
}

// Keep bytecode identity and every VM address in the same profile.
struct Hook {
    std::string action;
    uint32 next;
};
struct Mission {
    std::string name, message;
    int count, offset, globals, length, witness, rescued, markerSlot, clock;
    int duration, scale, threshold, streamThreshold, seek;
    uint32 hash;
    std::vector<int> guards;
    std::map<unsigned,Hook> hooks;
};
static const Mission& Profile()
{
    static const auto profile=[]() -> Mission {
        Mission m{};
        for (const auto& row:ModData::Rows("missions")) {
            if (row.empty()) continue;
            if (row[0]=="finale") {
                if (!m.name.empty() || row.size()<12 || row[1].empty() || row[1].size()>8) return {};
                m.name=row[1];
                size_t i=2;
                for (auto v:{&m.count,&m.offset,&m.globals,&m.length})
                    if (!ModData::Integer(row[i++],*v) || *v<=0) return {};
                if (m.count>MAX_NUM_MISSION_SCRIPTS || m.globals>SIZE_MAIN_SCRIPT ||
                    m.length>SIZE_MISSION_SCRIPT || row[6].size()!=8) return {};
                const auto* hex=row[6].data();
                const auto r=std::from_chars(hex,hex+8,m.hash,16);
                if (r.ec!=std::errc{} || r.ptr!=hex+8) return {};
                auto global=[&](int& n) {
                    return ModData::Integer(row[i++],n) && n>=8 && n%4==0 && n<=m.globals-4;
                };
                i=7;
                if (!global(m.witness) || !global(m.rescued) || !global(m.markerSlot) || !global(m.clock)) return {};
                while (i<row.size()) {
                    int slot;
                    if (!global(slot) || m.guards.size()>=64) return {};
                    m.guards.push_back(slot);
                }
            } else if (row[0]=="objective") {
                if (row.size()!=7 || !m.message.empty() || row[6].empty() || row[6].size()>=std::size(objective)) return {};
                size_t i=1;
                for (auto v:{&m.duration,&m.scale,&m.threshold,&m.streamThreshold,&m.seek})
                    if (!ModData::Integer(row[i++],*v) || *v<=0 || *v>3600000) return {};
                if (m.scale>255) return {};
                m.message=row[6];
            } else if (row[0]=="intercept" || row[0]=="bypass") {
                const bool bypass=row[0]=="bypass";
                if (row.size()<3) return {};
                const std::string action=bypass ? "bypass" : row[1];
                const bool jump=bypass || action=="jump" || action=="rescue" ||
                                action=="cue" || action=="seek" || action=="begin";
                if (!jump && action!="scene" && action!="black" && action!="reset") return {};
                size_t i=bypass ? 1 : 2;
                unsigned ip, next=0;
                if (row.size()!=i+(jump?2:1) || !ModData::Parse(row[i++],ip) ||
                    (jump && (!ModData::Parse(row[i],next) || next<=ip)) ||
                    !m.hooks.emplace(ip,Hook{action,next}).second) return {};
            }
        }
        if (m.name.empty() || m.message.empty()) return {};
        bool reset=false;
        for (const auto& h:m.hooks) {
            if (h.first>=unsigned(m.length) || h.second.next>=unsigned(m.length)) return {};
            if (h.second.action=="reset") reset=true;
        }
        if (!reset) return {};
        return m;
    }();
    return profile;
}

static bool Matches(const Mission& m)
{
    if (!BetaDamScene::Enabled() || CTheScripts::NumberOfMissionScripts!=m.count ||
        CTheScripts::MultiScriptArray[m.count-1]!=m.offset ||
        CTheScripts::GetSizeOfVariableSpace()!=m.globals ||
        !CStreaming::HasModelLoaded(BetaDamScene::Plan().rival)) return false;
    uint32 fingerprint = 2166136261u;
    for (int i=0;i<m.length;++i)
        fingerprint = (fingerprint ^ CTheScripts::ScriptSpace[SIZE_MAIN_SCRIPT + i]) * 16777619u;
    return fingerprint==m.hash;
}

static int32 Global(int32 offset)
{
    return *CTheScripts::GetPointerToScriptVariable(offset);
}

static CPed* Living(int32 handle)
{
    auto* pool = CPools::GetPedPool();
    if (handle < 0 || !pool || (handle >> 8) >= pool->GetSize()) return nullptr;
    auto* ped = pool->GetAt(handle);
    return ped && !ped->DyingOrDead() ? ped : nullptr;
}

static bool Rescued(const Mission& m)
{
    auto* maria = Living(Global(m.witness));
    auto* player = FindPlayerPed();
    if (!maria || !player || player->DyingOrDead() || Global(m.rescued) <= 0) return false;
    int32 next = -1;
    for (int32 slot : m.guards) {
        int32 handle = Global(slot);
        if (Living(handle)) {
            next = handle;
            break;
        }
    }
    const bool clear = next == -1;
    if (clear && maria->m_leader == player) return true;
    if (clear) next = Global(m.witness);
    if (next != target) {
        ClearTarget();
        target = next;
        marker = CRadar::SetEntityBlip(BLIP_CHAR, target,
            clear ? RADAR_TRACE_GREEN : RADAR_TRACE_RED, BLIP_DISPLAY_BOTH);
        if (marker != -1) CRadar::ChangeBlipScale(marker, m.scale);
    }
    return false;
}

static bool Step(CRunningScript& thread)
{
    if (!thread.m_bIsMissionScript || !thread.m_bMissionFlag || thread.m_nIp < SIZE_MAIN_SCRIPT)
        return false;
    const uint32 ip = thread.m_nIp - SIZE_MAIN_SCRIPT;
    const auto& m=Profile();
    auto found=m.hooks.find(ip);
    if (found==m.hooks.end()) return false;
    const auto& action=found->second.action;
    const auto redirect=[&]() { thread.SetIP(SIZE_MAIN_SCRIPT+found->second.next); };
    if (&thread != owner) {
        if (owner || (action!="begin" && action!="bypass") ||
            std::strncmp(thread.m_abScriptName,m.name.c_str(),8) || !Matches(m)) return false;
        if (action=="begin") {
            owner=&thread;
            CRadar::ClearBlip(Global(m.markerSlot));
            AsciiToUnicode(m.message.c_str(),objective);
            CMessages::AddMessageJumpQ(objective,m.duration,2);
        }
        redirect();
    } else if (action=="jump") {
        redirect();
    } else if (action=="rescue") {
        if (Rescued(m)) {
            ClearTarget();
            CMessages::ClearThisPrint(objective);
            redirect();
        }
    } else if (action=="black") {
        TheCamera.m_FadeTargetIsSplashScreen=false;
    } else if (action=="scene") {
        if (CStreaming::HasModelLoaded(BetaDamScene::Plan().rival) &&
            !BetaDamScene::Tick(Global(m.witness))) return true;
        BetaDamScene::Reset();
    } else if (action=="cue" || action=="seek") {
        const bool ending=MusicManager.GetMusicMode()==MUSICMODE_CUTSCENE &&
                          MusicManager.GetNextTrack()==STREAMED_SOUND_GAME_COMPLETED;
        if (action=="seek" || Global(m.clock)>=m.threshold ||
            (ending && SampleManager.GetStreamedFilePosition()>=unsigned(m.streamThreshold))) {
            if (ending) SampleManager.StartStreamedFile(STREAMED_SOUND_GAME_COMPLETED,m.seek);
            redirect();
        }
    } else if (action=="reset") {
        Reset();
    }
    return false;
}
} // namespace BetaDamMission
