// Only the parked van needs an establishing shot. Never lock input.
// Any movement hands the view back, even on the first frame.
namespace {
struct StoryShot {
    CVector source, focus;
    uint32 start = 0;
    bool active = false;
    bool ownsView() const {
        return TheCamera.WhoIsInControlOfTheCamera == CAMCONTROL_SCRIPT &&
               TheCamera.m_bLookingAtVector &&
               (TheCamera.m_vecFixedModeSource - source).MagnitudeSqr() < .0001f &&
               (TheCamera.m_vecFixedModeVector - focus).MagnitudeSqr() < .0001f;
    }
};
StoryShot storyShot;
}

bool BetaDarkelStory() { return CollectionFeatures::StoryDarkel(); }
void BetaEndShot() {
    if (!storyShot.active) return;
    storyShot.active = false;
    if (storyShot.ownsView() && !CCutsceneMgr::IsCutsceneProcessing() && !CReplay::IsPlayingBack()) {
        TheCamera.RestoreWithJumpCut();
        TheCamera.SetCameraDirectlyBehindForFollowPed_CamOnAString();
    }
}

bool BetaShotActive() { return storyShot.active; }
bool BetaHoldShot(uint32 now) {
    if (!storyShot.active) return false;
    auto* pad = CPad::GetPad(0);
    if (!storyShot.ownsView() || CCutsceneMgr::IsCutsceneProcessing() ||
        now-storyShot.start >= 1800 || pad->NewState.CheckForInput() ||
        pad->GetCharJustDown(' ') || pad->GetLeftMouseJustDown()) {
        BetaEndShot();
        return false;
    }
    return true;
}

void BetaStartShot(int job, Re3DarkelPoint subject, uint32 now) {
    if (!BetaDarkelStory() || (job != 0 && job != 1) || CReplay::IsPlayingBack() ||
        CCutsceneMgr::IsCutsceneProcessing() ||
        TheCamera.WhoIsInControlOfTheCamera != CAMCONTROL_GAME) return;
    // Same heading handoff as SET_PLAYER_HEADING. The briefing leaves the
    // player facing the side wall. Face down the tunnel before returning control.
    auto* player = FindPlayerPed();
    if (!player || player->bInVehicle) return;
    player->m_fRotationDest = player->m_fRotationCur = PI;
    player->SetHeading(PI);
    TheCamera.SetCameraDirectlyBehindForFollowPed_CamOnAString();
    if (job == 0) return;
    auto& shot = storyShot;
    shot.source = CVector(1317.65f, subject.y-6.2f, 15.65f);
    shot.focus = CVector(subject.x, subject.y, 15.65f);
    if (!CWorld::GetIsLineOfSightClear(shot.source, shot.focus, true,false,false,true,false,false))
        return;
    TheCamera.SetCamPositionForFixedMode(shot.source, CVector(0,0,0));
    TheCamera.TakeControlNoEntity(shot.focus, JUMP_CUT, CAMCONTROL_SCRIPT);
    shot.start = now;
    shot.active = true;
}
