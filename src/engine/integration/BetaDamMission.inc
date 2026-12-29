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

// PC CAT1 is the last mission. Hash its loaded code, not the entire SCM:
// Story Cars, Campus Heights and the optional job edits differ elsewhere.
static bool Matches()
{
    if (!BetaDamScene::Enabled() || CTheScripts::NumberOfMissionScripts != 80 ||
        CTheScripts::MultiScriptArray[79] != 597179 ||
        CTheScripts::GetSizeOfVariableSpace() != 17252 ||
        !CStreaming::HasModelLoaded(MI_SPECIAL02)) return false;
    uint32 fingerprint = 2166136261u;
    for (unsigned i = 0; i < 9374; ++i)
        fingerprint = (fingerprint ^ CTheScripts::ScriptSpace[SIZE_MAIN_SCRIPT + i]) * 16777619u;
    return fingerprint == 0x839636aeu;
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

static bool Rescued()
{
    auto* maria = Living(Global(552));
    auto* player = FindPlayerPed();
    if (!maria || !player || player->DyingOrDead() || Global(17208) <= 0) return false;
    // Only the five guards spawned with the hostages. Stragglers from the
    // road below and the pursuing truck are outside this encounter.
    const int32 guards[] = {17088, 17092, 17132, 17136, 17152};
    int32 next = -1;
    for (int32 slot : guards) {
        int32 handle = Global(slot);
        if (Living(handle)) {
            next = handle;
            break;
        }
    }
    const bool clear = next == -1;
    if (clear && maria->m_leader == player) return true;
    if (clear) next = Global(552);
    if (next != target) {
        ClearTarget();
        target = next;
        marker = CRadar::SetEntityBlip(BLIP_CHAR, target,
            clear ? RADAR_TRACE_GREEN : RADAR_TRACE_RED, BLIP_DISPLAY_BOTH);
        if (marker != -1) CRadar::ChangeBlipScale(marker, 3);
    }
    return false;
}

static bool Step(CRunningScript& thread)
{
    if (!thread.m_bIsMissionScript || !thread.m_bMissionFlag || thread.m_nIp < SIZE_MAIN_SCRIPT)
        return false;
    const uint32 ip = thread.m_nIp - SIZE_MAIN_SCRIPT;
    if (&thread != owner) {
        // The pursuit normally has a proofed helicopter. An early destruction
        // must not jump past the spawning of Maria and the platform guards.
        if (ip != 4220 && ip != 2340 && ip != 2681 && ip != 2785 && ip != 3550)
            return false;
        if (owner || memcmp(thread.m_abScriptName, "cat1", 5) || !Matches()) return false;
        if (ip != 4220) {
            thread.SetIP(thread.m_nIp + 7); // skip the GOTO to the retail explosion
            return false;
        }
        owner = &thread;
        CRadar::ClearBlip(Global(17048));
        AsciiToUnicode("~g~Take out the guards and get to Maria.", objective);
        CMessages::AddMessageJumpQ(objective, 5000, 2);
        thread.SetIP(SIZE_MAIN_SCRIPT + 4253); // keep the helicopter grounded and proofed
        return false;
    }

    switch (ip) {
    case 4313:
        // Keep the original WAIT, timeout, Maria death, proximity, follower
        // and guard AI logic. Replace just the helicopter loop condition.
        thread.SetIP(SIZE_MAIN_SCRIPT + 4326);
        break;
    case 4707:
        if (Rescued()) {
            ClearTarget();
            CMessages::ClearThisPrint(objective);
            thread.SetIP(SIZE_MAIN_SCRIPT + 4737); // CLEAR_ONSCREEN_TIMER
        }
        break;
    case 4742:
        // The grounded helicopter remains on the pad until stock cleanup.
        thread.SetIP(SIZE_MAIN_SCRIPT + 5272); // safety, input lock and black fade
        break;
    case 5396:
        // A black script fade normally draws the loading artwork.
        TheCamera.m_FadeTargetIsSplashScreen = false;
        break;
    case 5444:
        if (CStreaming::HasModelLoaded(MI_SPECIAL02) && !BetaDamScene::Tick())
            return true; // yield, preserving the VM's death/arrest check next frame
        BetaDamScene::Reset();
        break;
    case 6088:
    case 6123: {
        // END_J is Maria's last line on the stairs. END_K through END_U
        // report a fatal helicopter battle. Cut to the existing credits cue
        // in the same game stream, leaving the original track file untouched.
        const bool ending = MusicManager.GetMusicMode() == MUSICMODE_CUTSCENE &&
                            MusicManager.GetNextTrack() == STREAMED_SOUND_GAME_COMPLETED;
        // The last word ends after 31.5s, with END_K due at 31.901s.
        // OpenAL's decoded position can lead playback by one 250ms buffer.
        if (ip == 6123 || Global(596) >= 31750 ||
            (ending && SampleManager.GetStreamedFilePosition() >= 32000)) {
            if (ending)
                SampleManager.StartStreamedFile(STREAMED_SOUND_GAME_COMPLETED, 66666);
            thread.SetIP(SIZE_MAIN_SCRIPT + 6695); // ordinary end fade
        }
        break;
    }
    case 6738:
        thread.SetIP(SIZE_MAIN_SCRIPT + 6762); // CLEAR_PRINTS, CLEAR_CUTSCENE, credits
        break;
    case 6780: // failure, including death and arrest
    case 6867: // mission cleanup, also covers external cancellation
        Reset();
        break;
    }
    return false;
}
} // namespace BetaDamMission
