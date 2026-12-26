"""Install the optional scripted-scene fast-forward in the Collection player."""
import argparse
from pathlib import Path

from tools.collection import story_switch

ID = "beta-scene-skip"
NAME = "Scene Skip"
SCOPE = story_switch.SCOPE


def install(root):
    story_switch.install(root, ID, NAME)


def bind_native(edit):
    # Native flybys have their own skip button even without the Story mod.
    # Setup spans several logical ticks. Remember an edge only for this
    # startup, and leave the actual finish to the initialized camera.
    scene = "animation/CutsceneMgr.cpp"
    edit(scene, '#include "Pad.h"', '#include "Pad.h"\n#include "Frontend.h"')
    load = "switch (ms_cutsceneLoadStatus) {"
    edit(scene, load, """static bool pendingSkip = false;
    if (!ms_running || ms_cutsceneLoadStatus == CUTSCENE_LOADING_AUDIO)
        pendingSkip = false;

    """ + load)
    edit(scene, '''if (CGeneral::faststricmp(ms_cutsceneName, "end") && TheCamera.Cams[TheCamera.ActiveCam].Mode == CCam::MODE_FLYBY && ms_cutsceneLoadStatus == CUTSCENE_LOADING_0) {
\t\tif (CPad::GetPad(0)->GetCrossJustDown()
\t\t\t|| (CGame::playingIntro && CPad::GetPad(0)->GetStartJustDown())
\t\t\t|| CPad::GetPad(0)->GetLeftMouseJustDown()
\t\t\t|| CPad::GetPad(0)->GetEnterJustDown()
\t\t\t|| CPad::GetPad(0)->GetCharJustDown(' '))
\t\t\tFinishCutscene();
\t}''', '''if (!CGeneral::faststricmp(ms_cutsceneName, "end") || CTimer::GetIsPaused() ||
        FrontEndMenuManager.m_bMenuActive || FrontEndMenuManager.m_bGameNotLoaded ||
        FrontEndMenuManager.m_bWantToRestart || FrontEndMenuManager.m_bWantToLoad) {
        pendingSkip = false;
        return;
    }
    CPad* pad = CPad::GetPad(0);
    const bool pressed = pad->GetCrossJustDown() || (CGame::playingIntro && pad->GetStartJustDown()) ||
        pad->GetLeftMouseJustDown() || pad->GetEnterJustDown() || pad->GetCharJustDown(' ');
    if (ms_cutsceneLoadStatus != CUTSCENE_LOADING_0) {
        pendingSkip |= pressed;
        return;
    }
    if ((pendingSkip || pressed) && TheCamera.Cams[TheCamera.ActiveCam].Mode == CCam::MODE_FLYBY)
        FinishCutscene();
    pendingSkip = false;''')


def bind(edit):
    bind_native(edit)
    main = "core/main.cpp"
    skip = Path(__file__).with_name("StorySceneSkip.inc").read_text(encoding="ascii")
    edit(main, "void\nIdle(void *arg)", skip + "\nvoid\nIdle(void *arg)")
    edit(main, "for(uint32 i = 0; i < logicalFrames; i++){",
         "for(uint32 i = 0; i < logicalFrames || (StorySceneSkip::active && i < logicalFrames + 60); i++){")
    end = "\n\t\t}\n\t\tCTimer::SetTimeStepForRender();"
    edit(main, "DMAudio.Service();" + end,
         "DMAudio.Service();\n\t\t\tif (StorySceneSkip::active && !CTimer::GetIsPaused()) TheCamera.Process();"
         "\n\t\t\tif (StorySceneSkip::Enabled()) StorySceneSkip::Tick();" + end)
    edit(main, "CCredits::Render();\n\n\n\tif (gbShowTimebars)",
         "CCredits::Render();\n\tif (StorySceneSkip::active)\n"
         "\t\tCSprite2d::DrawRect(CRect(0,0,SCREEN_WIDTH,SCREEN_HEIGHT), CRGBA(0,0,0,255));\n\n\tif (gbShowTimebars)")

    # Complete the dialogue using the normal finished state. A mission can
    # wait on that state before it releases the camera and returns control.
    audio = "audio/AudioLogic.cpp"
    process = "void\ncAudioManager::ProcessMissionAudio()\n{"
    edit(audio, process, """namespace StorySceneSkip {
    extern bool active;
    bool MissionSpeechPlaying() { return AudioManager.IsMissionAudioSamplePlaying(); }
}

""" + process + """
    if (StorySceneSkip::active && m_bIsInitialised && m_nMissionAudioSampleIndex != NO_SAMPLE &&
        m_bIsMissionAudioAllowedToPlay && m_nMissionAudioPlayStatus != PLAY_STATUS_FINISHED) {
#ifdef GTA_PS2
        SampleManager.StopChannel(CHANNEL_MISSION_AUDIO);
#else
        SampleManager.StopStreamedFile(1);
#endif
        m_bIsMissionAudioPlaying = FALSE;
        m_bIsMissionAudioAllowedToPlay = FALSE;
        m_nMissionAudioPlayStatus = PLAY_STATUS_FINISHED;
        return;
    }""")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    install(parser.parse_args().collection)
