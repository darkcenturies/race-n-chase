// The last Story mission yields to this sequence under its own black fade.
// Every actor is a temporary double. The mission keeps its live ped handles,
// weapons and objectives until the usual cutscene and mission cleanup.
#include "BetaDamChoice.h"
#include "BetaDamMotion.inc"
#include "Particle.h"
#include "PointLights.h"
#include "World.h"
#include "ColPoint.h"
#include "BetaHeadImpact.h"
#include "FrameRate.h"
#include "BetaDamSound.inc"
#include "BetaDamDialogue.inc"

namespace BetaHeads { CObject* Detach(CPed*); }
namespace StorySceneSkip { extern bool active; }

namespace BetaDamScene {
using namespace BetaDamMotion;
enum PhaseId { Off, Opening, Choice, Execution, Mercy, Leaving };
struct Sequence {
    PhaseId phase = Off;
    unsigned began = 0;
    BetaDamChoice input;
    BetaDamDialogue::Dialogue dialogue;
    BetaDamSound::Cues sound;
    CPed *leadPed = nullptr, *wounded = nullptr, *witness = nullptr, *cop = nullptr;
    int32 playerRef = -1, mariaRef = -1, headRef = -1;
    bool playerVisible = false, mariaVisible = false, shot = false, imported = false;
    int steps = 0;
    CVector origin;
};
static Sequence scene;
static int Phase() { return scene.phase; }

static bool Enabled()
{
    return CollectionFeatures::BetaStory() && !CollectionFeatures::IiiAlpha() &&
           !CollectionFeatures::ForeverCampaign();
}

static CVector Point(float x, float y, float z)
{
    return scene.origin + CVector(x,y,z);
}

static void Place(CPed* actor, CVector p, float heading)
{
    actor->SetPosition(p);
    actor->SetHeading(heading);
    actor->m_fRotationCur = actor->m_fRotationDest = heading;
    actor->GetMatrix().UpdateRW();
    actor->UpdateRwFrame();
}

static CPed* Double(int model, bool female, CVector pos)
{
    auto* ped = new CCivilianPed(female ? PEDTYPE_CIVFEMALE : PEDTYPE_CIVMALE, model);
    ped->CharCreatedBy = MISSION_CHAR;
    ped->bRespondsToThreats = ped->bAllowMedicsToReviveMe = false;
    ped->bUsesCollision = false;
    ped->bMeleeProof = ped->bFireProof = ped->bCollisionProof = true;
    ped->bBulletProof = ped->bExplosionProof = true;
    ped->SetIsStatic(true);
    ped->SetPosition(pos);
    CWorld::Add(ped);
    return ped;
}

static void Reset()
{
    if (scene.phase == Off) return;
    scene.dialogue.Stop();
    if (auto* p = CPools::GetPed(scene.playerRef)) p->bIsVisible = scene.playerVisible;
    if (auto* p = CPools::GetPed(scene.mariaRef)) p->bIsVisible = scene.mariaVisible;
    if (scene.headRef != -1) {
        if (auto* part = CPools::GetObject(scene.headRef)) {
            CWorld::Remove(part);
            delete part;
        }
    }
    delete scene.cop;
    delete scene.witness;
    delete scene.wounded;
    delete scene.leadPed;
    Unload();
    TheCamera.SetWideScreenOff();
    TheCamera.RestoreWithJumpCut();
    scene = Sequence{};
}

static bool Begin()
{
    auto* player = FindPlayerPed();
    auto* maria = CPools::GetPed(*CTheScripts::GetPointerToScriptVariable(552));
    if (!player || !maria || CPools::GetPedPool()->GetNoOfFreeSpaces() < 4) return false;
    if (!CStreaming::HasModelLoaded(MI_COLT)) {
        CStreaming::RequestModel(MI_COLT, STREAMFLAGS_PRIORITY);
        CStreaming::LoadAllRequestedModels(false);
    }
    // Keep the entire walk north of the concrete parapet finials.
    const float x=-1170.4f, y=345.8f;
    bool found = false;
    const float floor = CWorld::FindGroundZFor3DCoord(x, y, 34.f, &found);
    scene.origin = CVector(x, y, found && floor > 28.f ? floor+1.f : 31.4f);
    scene.playerRef = CPools::GetPedRef(player);
    scene.mariaRef = CPools::GetPedRef(maria);
    scene.playerVisible = player->bIsVisible;
    scene.mariaVisible = maria->bIsVisible;
    player->bIsVisible = maria->bIsVisible = false;
    scene.leadPed = Double(player->GetModelIndex(), false, Point(-5.48f,.17f,0));
    scene.wounded = Double(MI_SPECIAL02, true, scene.origin);
    scene.witness = Double(maria->GetModelIndex(), true, Point(-3.85f,-1.62f,0));
    if (CStreaming::HasModelLoaded(MI_COLT)) {
        scene.leadPed->GiveWeapon(WEAPONTYPE_COLT45, 1);
        scene.leadPed->SetCurrentWeapon(WEAPONTYPE_COLT45);
    }
    scene.imported = Load();
    scene.dialogue.Prepare();
    scene.phase = Opening;
    scene.began = CTimer::GetTimeInMilliseconds();
    TheCamera.SetWideScreenOn();
    TheCamera.m_FadeTargetIsSplashScreen = false;
    TheCamera.Fade(.65f, FADE_IN);
    return true;
}

static void Aim(CVector from, CVector at)
{
    TheCamera.SetCamPositionForFixedMode(scene.origin+from, CVector(0,0,0));
    TheCamera.TakeControlNoEntity(scene.origin+at, JUMP_CUT, CAMCONTROL_SCRIPT);
}

// Keep the camera south of the line of action. The over-shoulder view
// settles on the injured woman and stays there for as long as needed.
static void FrameShot(Beat beat, float t)
{
    if (beat == Approach) {
        if (t < 3.25f) {
            float u = Ease(0.f,3.25f,t);
            Aim({-5.8f+1.6f*u,-5.45f,1.52f-.92f*u}, {-2.15f+.87f*u,0,-.08f});
        } else if (t < 5.65f) {
            Aim({-1.42f,-.79f,.24f}, {0,0,-.08f});
        } else if (t < 7.72f) {
            Aim({-2.27f,-.59f,.48f}, {-3.85f,-1.62f,.44f});
        } else if (t < 9.84f) {
            float u = Ease(7.72f,9.84f,t);
            Aim({-1.1f,-1.36f+.25f*u,.27f}, {-2.29f,.08f,.36f});
        } else {
            Aim({-3.75f,-.62f,.72f}, {-.42f,.04f,-.04f});
        }
    } else if (beat == Decide) {
        Aim({-3.75f,-.62f,.72f}, {-.42f,.04f,-.04f});
    } else if (beat == Shoot) {
        if (t < 1.94f) {
            float kick=.035f*Ease(.4f,.46f,t)*(1.f-Ease(.46f,.65f,t));
            Aim({-3.75f,-.62f,.72f}, {-.42f,.04f,-.04f+kick-.46f*Ease(.55f,1.64f,t)});
        } else if (t < 3.65f) {
            Aim({-2.07f,-.84f,.47f}, {-3.85f,-1.62f,.31f});
        } else {
            float u=Ease(3.65f,6.5f,t);
            Aim({1.77f+.55f*u,-2.14f,-.48f+.28f*u}, {-1.45f,0,-.28f});
        }
    } else if (t < 2.65f) {
        Aim({-1.14f,-1.36f,.25f}, {-2.35f,.08f,.32f-.17f*Ease(.6f,1.9f,t)});
    } else if (t < 5.65f) {
        Aim({-1.28f,-1.04f,.04f}, {0,0,-.14f});
    } else {
        float u=Ease(5.65f,9.f,t);
        Aim({-6.15f+.65f*u,-5.4f,1.25f+.48f*u}, {-1.36f+.94f*u,0,-.08f});
    }
}

static void Gunshot()
{
    scene.shot = true;
    CVector muzzle = scene.leadPed->GetNodePosition(PED_HANDR) + CVector(.26f,-.014f,-.073f);
    const CVector still(0,0,0);
    CPointLights::AddLight(CPointLights::LIGHT_POINT, muzzle, still, 4.f,
                          1.f,.7f,.18f,CPointLights::FOG_NONE,false);
    CParticle::AddParticle(PARTICLE_GUNFLASH_NOANIM, muzzle, still, nil, .16f);

    // Let the authored collapse finish instead of calling SetDie, which
    // starts a second animation and would drop the actor's mission items.
    CColPoint hit{};
    auto* victim = scene.wounded;
    const bool hasHead = victim->m_pFrames[PED_HEAD] != nullptr;
    hit.point = hasHead ? victim->GetNodePosition(PED_HEAD) : victim->GetPosition();
    scene.sound.Fire(scene.leadPed, hit.point);
    if (!hasHead) return;
    hit.normal = muzzle - hit.point;
    hit.normal.Normalise();
    ++CStats::HeadsPopped;
    if (auto* part = BetaHeads::Detach(scene.wounded)) {
        scene.headRef = CPools::GetObjectRef(part);
        scene.wounded->bBodyPartJustCameOff = true;
        scene.wounded->m_bodyPartBleeding = PED_HEAD;
        BetaHeadImpact::spray(part,hit,16);
    } else {
        BetaHeadImpact::spray(scene.wounded,hit,16);
    }
}

static void HeadshotFountain(float t)
{
    auto* actor = scene.wounded;
    const bool active = CGame::nastyGame && t < 1.94f && actor->m_pFrames[PED_HEAD];
    if (actor->bBodyPartJustCameOff && actor->m_bodyPartBleeding == PED_HEAD) {
        // CPed::PreRender follows the animated neck and emits the classic
        // pulsing jet. Supply only the animation flag normally owned by SetDie.
        actor->bIsPedDieAnimPlaying = active;
        return;
    }

    // An intact or skinned head must keep its visibility flags. Match the
    // native effects clock and velocity without forcing Detached Heads on.
    if (!active || !ExtendedTick(FrEffects) || (ExtendedTickCounter(FrEffects) & 7) <= 3) return;
    const CVector source = actor->GetNodePosition(PED_HEAD);
    const CVector jet = .1f * actor->GetUp();
    for (int i=0; i<4; ++i)
        CParticle::AddParticle(PARTICLE_BLOOD_SPURT,source,jet);
}

static void Perform(Beat beat, float t)
{
    const float distance = beat == Approach ? Advance(t) : 3.03f;
    if (beat == Spare) {
        auto depart = [t](CPed* ped, CVector start, bool female) {
            const float angle = DepartureHeading(t,female);
            const float travel = DepartureDistance(t,female);
            Place(ped, start+CVector(-Sin(angle)*travel,Cos(angle)*travel,0), angle);
        };
        depart(scene.leadPed, Point(-2.45f,.17f,0), false);
        depart(scene.witness, Point(-3.85f,-1.62f,0), true);
    } else {
        Place(scene.leadPed, Point(-5.48f+distance,.17f,0), -HALFPI);
        Place(scene.witness, Point(-3.85f,-1.62f,0), -1.02f);
    }
    Place(scene.wounded, scene.origin, HALFPI);
    Pose(scene.leadPed,scene.wounded,scene.witness,beat,t);
    auto& dialogue = scene.dialogue;
    const bool skip = StorySceneSkip::active;
    if (beat == Approach) {
        dialogue.Cue(BetaDamDialogue::Business,t,3.32f,"Shooting you was only business, amigo.",.08f,skip);
        dialogue.Cue(BetaDamDialogue::Listen,t,5.69f,"Listen! I've seen too much killing!",-.12f,skip);
    } else if (beat == Shoot) {
        dialogue.Cue(BetaDamDialogue::Blood,t,2.01f,"Too much blood, I...",-.12f,skip);
    } else if (beat == Spare) {
        dialogue.Cue(BetaDamDialogue::Learned,t,2.89f,"But you haven't learned.",.08f,skip);
        dialogue.Cue(BetaDamDialogue::Leave,t,5.77f,"Look, I've gotta get out of here.",-.18f,skip);
    }
    if (beat == Approach && scene.steps < 6 && distance > .22f+.5f*scene.steps) {
        ++scene.steps;
        DMAudio.PlayOneShot(scene.leadPed->m_audioEntityId,SOUND_STEP_START,1.f);
    }
    if (beat == Shoot && t >= .4f) {
#ifdef PED_SKIN
        if (IsClumpSkinned(scene.wounded->GetClump())) scene.wounded->UpdateRpHAnim();
#endif
        if (!scene.shot) Gunshot();
        HeadshotFountain(t);
        scene.sound.Update(scene.wounded);
    }
    if (beat == Spare && t >= 2.55f) {
        float arrival = t-2.55f;
        const float u=Unit(arrival/4.2f);
        CVector pos=Point(.85f+2.6f*(1.f-u),1.34f+4.5f*(1.f-u),0);
        if (!scene.cop && CStreaming::HasModelLoaded(MI_COP) &&
            CPools::GetPedPool()->GetNoOfFreeSpaces() >= 1) {
            scene.cop = Double(MI_COP,false,pos);
            if (CStreaming::HasModelLoaded(MI_COLT)) {
                scene.cop->GiveWeapon(WEAPONTYPE_COLT45,17);
                scene.cop->SetCurrentWeapon(WEAPONTYPE_COLT45);
            }
        }
        if (scene.cop) {
            Place(scene.cop,pos,2.6f);
            Officer(scene.cop,arrival);
        }
        const float flash = Sin(arrival*11.f);
        CPointLights::AddLight(CPointLights::LIGHT_POINT, Point(.6f,1.f,.9f),
            CVector(0,0,0),5.f,Max(flash,0.f),.04f,Max(-flash,0.f),CPointLights::FOG_NONE,false);
    }
    FrameShot(beat,t);
}

static bool Tick()
{
    if (scene.phase == Off && !Begin()) return true;
    const unsigned now = CTimer::GetTimeInMilliseconds();
    unsigned ms = now - scene.began;
    if (scene.phase == Leaving) return ms >= 900;
    if (scene.phase == Opening && ms >= 11000) {
        scene.phase = Choice;
        scene.began = now;
        ms = 0;
    }
    if (scene.phase == Choice && ms >= 350) {
        // Use the player's mapped actions on a snapshot. The live pad stays
        // locked throughout so neither action can affect the real player.
        CPad actions = *CPad::GetPad(0);
        actions.DisablePlayerControls = PLAYERCONTROL_ENABLED;
        auto result = scene.input.Poll(now, actions.GetWeapon() != 0,
                                      actions.GetPedWalkUpDown() > 56);
        if (result != BetaDamChoice::Waiting) {
            scene.phase = result == BetaDamChoice::Execute ? Execution : Mercy;
            scene.began = now;
            ms = 0;
        }
    }
    const Beat beat = scene.phase == Opening ? Approach : scene.phase == Choice ? Decide :
                      scene.phase == Execution ? Shoot : Spare;
    Perform(beat, ms*.001f);
    if ((beat == Shoot && ms >= 6500) || (beat == Spare && ms >= 9000)) {
        scene.phase = Leaving;
        scene.began = now;
        TheCamera.Fade(.8f, FADE_OUT);
    }
    return false;
}
} // namespace BetaDamScene

void BetaDamAudioFrame()
{
    auto& scene = BetaDamScene::scene;
    if (scene.phase != BetaDamScene::Off)
        scene.dialogue.Sync(CTimer::GetIsPaused(),StorySceneSkip::active);
}

// All three rotor loops reach full volume at the distance of these close-ups.
// Bring just the landed aircraft under the actors as the shot settles.
uint8 BetaDamRotorVolume(const CHeli* heli, uint8 volume)
{
    const auto& scene = BetaDamScene::scene;
    if (scene.phase == BetaDamScene::Off || heli != CHeli::FindPointerToCatalinasHeli())
        return volume;
    const float t = (CTimer::GetTimeInMilliseconds()-scene.began)*.001f;
    const float settle = scene.phase == BetaDamScene::Opening ?
        BetaDamMotion::Ease(0.f,1.9f,t) : 1.f;
    return uint8(volume*(.48f-.39f*settle)+.5f);
}

bool BetaDamAwaitingChoice()
{
    return BetaDamScene::Phase() == BetaDamScene::Choice;
}

// Fixed cameras restore the physical player's visibility after scripts run.
// Cull at render time so he cannot appear behind his double. Leave the actual
// pickups, timers and inventory untouched while hiding their spinning icons.
bool BetaDamHidden(CEntity* entity)
{
    return BetaDamScene::Phase() != BetaDamScene::Off &&
        ((entity->IsPed() && entity == FindPlayerPed()) ||
         (entity->IsObject() && static_cast<CObject*>(entity)->bIsPickup));
}

const char* BetaDamPrompt()
{
    if (!BetaDamAwaitingChoice()) {
        const auto& voice = BetaDamScene::scene.dialogue;
        if (voice.caption && FrontEndMenuManager.m_PrefsShowSubtitles &&
            int32(voice.until-CTimer::GetTimeInMilliseconds()) > 0) return voice.caption;
        return nullptr;
    }
    return BetaDamScene::scene.input.retreating ?
        "Keep moving back to leave her for the cops." :
        "Fire to kill Catalina. Hold Move Back to leave her for the cops.";
}
