#include "DialogueHost.h"
#include "PlayerPed.h"
#include "Pools.h"
#include "Vehicle.h"

// Consume the original mission, physics, loading and fade ticks, including
// the authored end of the scene. Never jump the script instruction pointer.
namespace StorySceneSkip {
bool active = false;
static bool pendingPress = false;
static bool Enabled()
{
    // Cancel both running and queued skips if the switch is turned off.
    return active || pendingPress || CollectionFeatures::BetaSceneSkip();
}

extern bool MissionSpeechPlaying();
static bool ScriptCameraLocked()
{
    return !RsGlobal.quit && !FrontEndMenuManager.m_bGameNotLoaded &&
        !FrontEndMenuManager.m_bMenuActive && !FrontEndMenuManager.m_bWantToLoad &&
        !FrontEndMenuManager.m_bWantToRestart && !CTimer::GetIsPaused() &&
        !CReplay::IsPlayingBack() && !CPhotoMode::IsPhotoModeEnabled() &&
        !CGame::playingIntro && !CCutsceneMgr::IsCutsceneProcessing() &&
        FindPlayerPed() && !FindPlayerPed()->DyingOrDead() &&
        (CPad::GetPad(0)->DisablePlayerControls & PLAYERCONTROL_PLAYERINFO) &&
        ((TheCamera.m_WideScreenOn && !TheCamera.m_bWantsToSwitchWidescreenOff) ||
          TheCamera.WhoIsInControlOfTheCamera == CAMCONTROL_SCRIPT || MissionSpeechPlaying());
}

static void Tick()
{
    static bool armed = false;
    static unsigned remaining = 0;
    bool ok = CollectionFeatures::BetaSceneSkip() && ScriptCameraLocked();
    CPad *pad = CPad::GetPad(0);
    if (active) {
        if (!ok || --remaining == 0) {
            active = false;
            armed = false;
            Re3DialogueReset();
        }
    } else {
        const bool pressed = ok && (pad->GetCrossJustDown() || pad->GetLeftMouseJustDown() ||
                                    pad->GetEnterJustDown() || pad->GetCharJustDown(' '));
        // Confirm a new script lock for two logical ticks. Remember a tap on
        // the first tick, but never carry it across a released lock or menu.
        if (ok && armed && (pendingPress || pressed)) {
            remaining = 30*90;
            active = true;
            Re3DialogueReset();
        }
        pendingPress = !armed && pressed;
        armed = ok;
    }
}
} // namespace StorySceneSkip
