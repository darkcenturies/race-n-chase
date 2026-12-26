#include <cstdio>
#include <cstring>
#include <initializer_list>

using uint32 = unsigned;
enum { FADE_0, CAMCONTROL_SCRIPT, PLAYERCONTROL_PLAYERINFO = 32 };
struct { bool quit; } RsGlobal;
struct { bool m_bGameNotLoaded, m_bMenuActive, m_bWantToLoad, m_bWantToRestart; } FrontEndMenuManager;
namespace CTimer { bool paused; bool GetIsPaused() { return paused; } }
namespace CReplay { bool IsPlayingBack() { return false; } }
namespace CPhotoMode { bool IsPhotoModeEnabled() { return false; } }
namespace CGame { bool playingIntro; }
namespace CCutsceneMgr { bool IsCutsceneProcessing() { return false; } }
struct Ped { bool DyingOrDead() { return false; } };
Ped* FindPlayerPed() { static Ped p; return &p; }
struct CCam { enum { MODE_FLYBY = 1 }; int Mode; };
struct {
    CCam Cams[1];
    int ActiveCam;
    bool m_WideScreenOn, m_bWantsToSwitchWidescreenOff;
    int WhoIsInControlOfTheCamera;
    int GetScreenFadeStatus() const { return FADE_0; }
} TheCamera;
struct CPad {
    int DisablePlayerControls;
    struct { int Cross; } NewState, OldState;
    struct Keyboard { int VK_KEYS[256]; };
    inline static Keyboard NewKeyState;
    bool mouse, enter, start;
    bool GetStartJustDown() const { return start; }
    bool GetCrossJustDown() const { return NewState.Cross && !OldState.Cross; }
    bool GetLeftMouseJustDown() const { return mouse; }
    bool GetEnterJustDown() const { return enter; }
    bool GetCharJustDown(int k) const { return NewKeyState.VK_KEYS[k] != 0; }
    bool ArePlayerControlsDisabled() const { return DisablePlayerControls != 0; }
    static CPad* GetPad(int) { static CPad pad; return &pad; }
};
namespace CollectionFeatures {
    bool enabled, early;
    bool BetaSceneSkip() { return enabled; }
    bool Enabled(const char* name) { return !strcmp(name, "STORY_SKIP_CHECK") || early; }
}
namespace StorySceneSkip { bool MissionSpeechPlaying() { return false; } }
unsigned RsTimer() { static unsigned ms; return ++ms; }
static int resets;
void Re3DialogueReset() { ++resets; }

#include "Skip.inc"

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (false)

namespace CGeneral { int faststricmp(const char* a, const char* b) { return _stricmp(a, b); } }
namespace CCutsceneMgr {
    int ms_cutsceneLoadStatus, finishes;
    bool ms_running;
    const char* ms_cutsceneName;
    void FinishCutscene() { ++finishes; }
    void Update() {
        enum { CUTSCENE_LOADING_0, CUTSCENE_LOADING_AUDIO };
        #include "NativeSkip.inc"
    }
}

int nativeChecks()
{
    using namespace CCutsceneMgr;
    auto& pad = *CPad::GetPad(0);
    auto begin = [](const char* name) {
        ms_cutsceneLoadStatus = 1;
        ms_running = false;
        ms_cutsceneName = name;
        TheCamera.Cams[0].Mode = CCam::MODE_FLYBY;
        finishes = 0;
    };
    for (int tap = 1; tap <= 4; ++tap) {
        begin("BET");
        for (int tick = 1; tick <= 5; ++tick) {
            pad.NewState.Cross = tick == tap;
            Update();
            CHECK(finishes == (tick >= 4 ? 1 : 0));
        }
    }
    for (int cancel = 0; cancel != 5; ++cancel) {
        begin(cancel == 0 ? "END" : "JB");
        pad.mouse = true;
        Update();
        pad.mouse = false;
        if (cancel == 1) FrontEndMenuManager.m_bMenuActive = true;
        if (cancel == 2) CTimer::paused = true;
        if (cancel == 3) begin("L1_LG");
        if (cancel == 4) TheCamera.Cams[0].Mode = 0;
        Update();
        FrontEndMenuManager.m_bMenuActive = CTimer::paused = false;
        Update();
        Update();
        TheCamera.Cams[0].Mode = CCam::MODE_FLYBY;
        Update();
        CHECK(finishes == 0);
    }
    // Holding the button that started a new game cannot skip the opening.
    begin("BET");
    pad.OldState.Cross = pad.NewState.Cross = 255;
    for (int tick = 0; tick < 6; ++tick) Update();
    CHECK(finishes == 0);
    pad.OldState.Cross = pad.NewState.Cross = 0;
    // Start only skips an intro.
    for (auto intro : {false, true}) {
        begin("JB");
        CGame::playingIntro = intro;
        pad.start = true;
        Update();
        pad.start = false;
        Update();
        Update();
        Update();
        CHECK(finishes == int(intro));
    }
    return 0;
}

int main(int, char** argv)
{
    using namespace StorySceneSkip;
    auto& pad = *CPad::GetPad(0);
    auto lock = [&](bool held) {
        pad.DisablePlayerControls = held ? PLAYERCONTROL_PLAYERINFO : 0;
        TheCamera.m_WideScreenOn = held;
    };
    auto update = [&]() { if (Enabled()) Tick(); };
    CollectionFeatures::early = strcmp(argv[1], "cross") != 0;
    CollectionFeatures::enabled = strcmp(argv[1], "off") != 0;
    // Run the same verifier ordering as the game, including key release.
    for (int i = 0; i <= 15; ++i) {
        lock(i < 14);
        pad.NewState.Cross = 0;
        VerifyStorySkip(ScriptCameraLocked(), active);
        update();
    }
    CHECK(!active && !pad.GetCharJustDown(' '));
    CHECK(resets == (CollectionFeatures::enabled ? 2 : 0));
    CollectionFeatures::enabled = true;
    for (int cancel = 0; cancel != 4; ++cancel) {
        lock(true);
        pad.mouse = true;
        update();
        pad.mouse = false;
        CHECK(!active);
        if (cancel == 0) lock(false);
        if (cancel == 1) FrontEndMenuManager.m_bMenuActive = true;
        if (cancel == 2) CollectionFeatures::enabled = false;
        if (cancel == 3) CGame::playingIntro = true;
        update();
        CHECK(!active);
        lock(true);
        FrontEndMenuManager.m_bMenuActive = CGame::playingIntro = false;
        CollectionFeatures::enabled = true;
        update();
        update();
        CHECK(!active);
        pad.enter = true;
        update();
        pad.enter = false;
        CHECK(active);
        lock(false);
        update();
        CHECK(!active);
    }
    return nativeChecks();
}
