// The last Story mission yields to this sequence under its own black fade.
// Every actor is a temporary double. The mission keeps its live ped handles,
// weapons and objectives until the usual cutscene and mission cleanup.
#include "BetaDamChoice.h"
#include "WeaponInfo.h"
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

struct Shot {
    float start, from[3], to[3], begin, end, move[3], pan[3], kick, peak, stop, height;
};
struct Direction {
    std::vector<Shot> shots[4];
    std::string prompt, retreat;
    float x,y,ray,floorMin,fallback,leadX,leadY,witnessX,witnessY,witnessHeading;
    float fadeIn,fadeOut,gun,sprayEnd;
    int opening,delay,execution,mercy,exit;
    int rival, officer, leadRounds, officerRounds, steps, impactDelay, threshold, hold, spray, jets;
    eWeaponType weapon;
    float lift, leadHeading, rivalHeading;
    float arrival, travel, officerX, officerY, dx, dy, heading, rate, lx, ly, lz, radius, green;
    float mx, my, mz, range, red, glow, blue, flash, jet;
    float firstStep, stride, settle, rotorStart, rotorEnd;
    bool valid;
};

static const Direction& Plan()
{
    static const auto plan=[]() -> Direction {
        Direction d{};
        bool stage=false, timing=false, cast=false, arrival=false, muzzle=false, cues=false;
        for (const auto& row : ModData::Rows("missions")) {
            if (row.empty()) continue;
            size_t i=1;
            auto number=[&](float& n) {
                return i<row.size() && ModData::Number(row[i++],n) && n>=-4096 && n<=4096;
            };
            auto duration=[&](int& n) {
                return i<row.size() && ModData::Integer(row[i++],n) && n>0 && n<=120000;
            };
            auto integer=[&](int& n,int lo,int hi) {
                return i<row.size() && ModData::Integer(row[i++],n) && n>=lo && n<=hi;
            };
            if (row[0]=="cast") {
                int weapon;
                if (cast || row.size()!=9 || !integer(d.rival,MI_SPECIAL01,MI_SPECIAL04) ||
                    !integer(d.officer,MI_COP,MI_ARMY) || !integer(weapon,WEAPONTYPE_COLT45,WEAPONTYPE_SNIPERRIFLE) ||
                    !integer(d.leadRounds,1,999) || !integer(d.officerRounds,1,999) ||
                    !number(d.lift) || !number(d.leadHeading) || !number(d.rivalHeading)) return {};
                d.weapon=eWeaponType(weapon);
                cast=true;
            } else if (row[0]=="arrival") {
                if (arrival || row.size()!=14) return {};
                for (auto v:{&d.arrival,&d.travel,&d.officerX,&d.officerY,&d.dx,&d.dy,&d.heading,
                             &d.rate,&d.lx,&d.ly,&d.lz,&d.radius,&d.green})
                    if (!number(*v)) return {};
                if (d.arrival<0 || d.travel<=0 || d.radius<=0 || d.green<0 || d.green>1) return {};
                arrival=true;
            } else if (row[0]=="muzzle") {
                if (muzzle || row.size()!=12) return {};
                for (auto v:{&d.mx,&d.my,&d.mz,&d.range,&d.red,&d.glow,&d.blue,&d.flash})
                    if (!number(*v)) return {};
                if (!integer(d.spray,0,64) || !number(d.jet) || !integer(d.jets,0,32) ||
                    d.range<=0 || d.flash<0 || d.jet<0 || d.red<0 || d.glow<0 || d.blue<0) return {};
                muzzle=true;
            } else if (row[0]=="cues") {
                if (cues || row.size()!=10 || !integer(d.steps,0,100) || !number(d.firstStep) ||
                    !number(d.stride) || d.stride<=0 || !number(d.settle) || d.settle<=0 ||
                    !number(d.rotorStart) || !number(d.rotorEnd) || d.rotorStart<0 || d.rotorStart>1 ||
                    d.rotorEnd<0 || d.rotorEnd>1 || !integer(d.impactDelay,0,60000) ||
                    !integer(d.threshold,0,127) || !integer(d.hold,1,60000)) return {};
                cues=true;
            } else if (row[0]=="prompt") {
                if (row.size()!=3 || row[1].size()>120 || row[2].size()>120) return {};
                d.prompt=row[1];
                d.retreat=row[2];
            } else if (row[0]=="stage") {
                if (stage || row.size()!=11 || !number(d.x) || !number(d.y) || !number(d.ray) ||
                    !number(d.floorMin) || !number(d.fallback) || !number(d.leadX) || !number(d.leadY) ||
                    !number(d.witnessX) || !number(d.witnessY) || !number(d.witnessHeading)) return {};
                stage=true;
            } else if (row[0]=="timing") {
                if (timing || row.size()!=10 || !duration(d.opening) || !duration(d.delay) ||
                    !duration(d.execution) || !duration(d.mercy) || !duration(d.exit) ||
                    !number(d.fadeIn) || !number(d.fadeOut) || !number(d.gun) || !number(d.sprayEnd) ||
                    d.fadeIn<=0 || d.fadeOut<=0 || d.fadeOut*1000>d.exit ||
                    d.gun<0 || d.gun>=d.sprayEnd || d.sprayEnd*1000>d.execution) return {};
                timing=true;
            } else if (row[0]=="shot") {
                int beat;
                Shot shot{};
                if ((row.size()!=9 && row.size()!=17 && row.size()!=21) ||
                    !ModData::Integer(row[i++],beat) || beat<0 || beat>3 || !number(shot.start)) return {};
                auto& track=d.shots[beat];
                if (track.empty() ? shot.start!=0 : shot.start<=track.back().start) return {};
                for (auto& f:shot.from) if (!number(f)) return {};
                for (auto& f:shot.to) if (!number(f)) return {};
                if (row.size()>=17) {
                    if (!number(shot.begin) || !number(shot.end) || shot.begin>=shot.end) return {};
                    for (auto& f:shot.move) if (!number(f)) return {};
                    for (auto& f:shot.pan) if (!number(f)) return {};
                }
                if (row.size()==21 && (!number(shot.kick) || !number(shot.peak) || !number(shot.stop) ||
                    !number(shot.height) || shot.kick>=shot.peak || shot.peak>=shot.stop)) return {};
                track.push_back(shot);
            }
        }
        for (const auto& track : d.shots) if (track.empty()) return {};
        d.valid=stage && timing && cast && arrival && muzzle && cues && !d.prompt.empty() && !d.retreat.empty();
        return d;
    }();
    return plan;
}

static bool Enabled()
{
    return CollectionFeatures::SessionPolicy("Finale") && Plan().valid && Motion().valid && !BetaDamDialogue::Script().empty();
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

static bool Begin(int witness)
{
    auto* player = FindPlayerPed();
    auto* pool=CPools::GetPedPool();
    if (!pool || witness<0 || (witness>>8)>=pool->GetSize()) return false;
    auto* maria=pool->GetAt(witness);
    if (!player || !maria || CPools::GetPedPool()->GetNoOfFreeSpaces() < 4) return false;
    const auto& d=Plan();
    const auto weaponModel=CWeaponInfo::GetWeaponInfo(d.weapon)->m_nModelId;
    if (weaponModel<0 || weaponModel>=MODELINFOSIZE) return false;
    if (!CStreaming::HasModelLoaded(weaponModel)) {
        CStreaming::RequestModel(weaponModel, STREAMFLAGS_PRIORITY);
        CStreaming::LoadAllRequestedModels(false);
    }
    // Keep the entire walk north of the concrete parapet finials.
    const float x=d.x, y=d.y;
    bool found = false;
    const float floor = CWorld::FindGroundZFor3DCoord(x, y, d.ray, &found);
    scene.origin = CVector(x, y, found && floor > d.floorMin ? floor+d.lift : d.fallback);
    scene.playerRef = CPools::GetPedRef(player);
    scene.mariaRef = CPools::GetPedRef(maria);
    scene.playerVisible = player->bIsVisible;
    scene.mariaVisible = maria->bIsVisible;
    player->bIsVisible = maria->bIsVisible = false;
    scene.leadPed = Double(player->GetModelIndex(), false, Point(d.leadX,d.leadY,0));
    scene.wounded = Double(d.rival, true, scene.origin);
    scene.witness = Double(maria->GetModelIndex(), true, Point(d.witnessX,d.witnessY,0));
    if (CStreaming::HasModelLoaded(weaponModel)) {
        scene.leadPed->GiveWeapon(d.weapon, d.leadRounds);
        scene.leadPed->SetCurrentWeapon(d.weapon);
    }
    scene.imported = Load(d.opening*.001f);
    scene.dialogue.Prepare();
    scene.phase = Opening;
    scene.began = CTimer::GetTimeInMilliseconds();
    TheCamera.SetWideScreenOn();
    TheCamera.m_FadeTargetIsSplashScreen = false;
    TheCamera.Fade(d.fadeIn, FADE_IN);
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
    const auto& track=Plan().shots[beat];
    const Shot* selected=&track.front();
    for (const auto& shot : track) {
        if (t<shot.start) break;
        selected=&shot;
    }
    const auto& s=*selected;
    float u=s.end>s.begin ? Ease(s.begin,s.end,t) : 0.f;
    float kick=s.height ? s.height*Ease(s.kick,s.peak,t)*(1.f-Ease(s.peak,s.stop,t)) : 0.f;
    Aim({s.from[0]+u*s.move[0],s.from[1]+u*s.move[1],s.from[2]+u*s.move[2]},
        {s.to[0]+u*s.pan[0],s.to[1]+u*s.pan[1],s.to[2]+u*s.pan[2]+kick});
}

static void Gunshot()
{
    const auto& d=Plan();
    scene.shot = true;
    CVector muzzle = scene.leadPed->GetNodePosition(PED_HANDR) + CVector(d.mx,d.my,d.mz);
    const CVector still(0,0,0);
    CPointLights::AddLight(CPointLights::LIGHT_POINT, muzzle, still, d.range,
                          d.red,d.glow,d.blue,CPointLights::FOG_NONE,false);
    CParticle::AddParticle(PARTICLE_GUNFLASH_NOANIM, muzzle, still, nil, d.flash);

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
        BetaHeadImpact::spray(part,hit,d.spray);
    } else {
        BetaHeadImpact::spray(scene.wounded,hit,d.spray);
    }
}

static void HeadshotFountain(float t)
{
    auto* actor = scene.wounded;
    const bool active = CGame::nastyGame && t < Plan().sprayEnd && actor->m_pFrames[PED_HEAD];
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
    const CVector jet = Plan().jet * actor->GetUp();
    for (int i=0; i<Plan().jets; ++i)
        CParticle::AddParticle(PARTICLE_BLOOD_SPURT,source,jet);
}

static void Perform(Beat beat, float t)
{
    const auto& d=Plan();
    const float distance = beat == Approach ? Advance(t) : Motion().walkDistance;
    if (beat == Spare) {
        auto depart = [t](CPed* ped, CVector start, bool female) {
            const float angle = DepartureHeading(t,female);
            const float travel = DepartureDistance(t,female);
            Place(ped, start+CVector(-Sin(angle)*travel,Cos(angle)*travel,0), angle);
        };
        depart(scene.leadPed, Point(d.leadX+distance,d.leadY,0), false);
        depart(scene.witness, Point(d.witnessX,d.witnessY,0), true);
    } else {
        Place(scene.leadPed, Point(d.leadX+distance,d.leadY,0), d.leadHeading);
        Place(scene.witness, Point(d.witnessX,d.witnessY,0), d.witnessHeading);
    }
    Place(scene.wounded, scene.origin, d.rivalHeading);
    Pose(scene.leadPed,scene.wounded,scene.witness,beat,t,d.opening*.001f,d.gun);
    auto& dialogue = scene.dialogue;
    const bool skip = StorySceneSkip::active;
    const auto& script=BetaDamDialogue::Script();
    for (int id=0; id<int(script.size()); ++id)
        if (script[id].beat==beat) dialogue.Cue(id,t,skip);
    if (beat == Approach && scene.steps < d.steps && distance > d.firstStep+d.stride*scene.steps) {
        ++scene.steps;
        DMAudio.PlayOneShot(scene.leadPed->m_audioEntityId,SOUND_STEP_START,1.f);
    }
    if (beat == Shoot && t >= d.gun) {
#ifdef PED_SKIN
        if (IsClumpSkinned(scene.wounded->GetClump())) scene.wounded->UpdateRpHAnim();
#endif
        if (!scene.shot) Gunshot();
        HeadshotFountain(t);
        scene.sound.Update(scene.wounded,d.impactDelay);
    }
    if (beat == Spare && t >= d.arrival) {
        float arrival = t-d.arrival;
        const float u=Unit(arrival/d.travel);
        CVector pos=Point(d.officerX+d.dx*(1.f-u),d.officerY+d.dy*(1.f-u),0);
        if (!scene.cop && CStreaming::HasModelLoaded(d.officer) &&
            CPools::GetPedPool()->GetNoOfFreeSpaces() >= 1) {
            scene.cop = Double(d.officer,false,pos);
            if (CStreaming::HasModelLoaded(CWeaponInfo::GetWeaponInfo(d.weapon)->m_nModelId)) {
                scene.cop->GiveWeapon(d.weapon,d.officerRounds);
                scene.cop->SetCurrentWeapon(d.weapon);
            }
        }
        if (scene.cop) {
            Place(scene.cop,pos,d.heading);
            Officer(scene.cop,arrival);
        }
        const float flash = Sin(arrival*d.rate);
        CPointLights::AddLight(CPointLights::LIGHT_POINT, Point(d.lx,d.ly,d.lz),
            CVector(0,0,0),d.radius,Max(flash,0.f),d.green,Max(-flash,0.f),CPointLights::FOG_NONE,false);
    }
    FrameShot(beat,t);
}

static bool Tick(int witness)
{
    if (scene.phase == Off && !Begin(witness)) return true;
    const unsigned now = CTimer::GetTimeInMilliseconds();
    const auto& d=Plan();
    unsigned ms = now - scene.began;
    if (scene.phase == Leaving) return ms >= unsigned(d.exit);
    if (scene.phase == Opening && ms >= unsigned(d.opening)) {
        scene.phase = Choice;
        scene.began = now;
        ms = 0;
    }
    if (scene.phase == Choice && ms >= unsigned(d.delay)) {
        // Use the player's mapped actions on a snapshot. The live pad stays
        // locked throughout so neither action can affect the real player.
        CPad actions = *CPad::GetPad(0);
        actions.DisablePlayerControls = PLAYERCONTROL_ENABLED;
        auto result = scene.input.Poll(now, actions.GetWeapon() != 0,
                                      actions.GetPedWalkUpDown() > d.threshold, d.hold);
        if (result != BetaDamChoice::Waiting) {
            scene.phase = result == BetaDamChoice::Execute ? Execution : Mercy;
            scene.began = now;
            ms = 0;
        }
    }
    const Beat beat = scene.phase == Opening ? Approach : scene.phase == Choice ? Decide :
                      scene.phase == Execution ? Shoot : Spare;
    Perform(beat, ms*.001f);
    if ((beat == Shoot && ms >= unsigned(d.execution)) || (beat == Spare && ms >= unsigned(d.mercy))) {
        scene.phase = Leaving;
        scene.began = now;
        TheCamera.Fade(d.fadeOut, FADE_OUT);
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
    const auto& d=BetaDamScene::Plan();
    const float settle = scene.phase == BetaDamScene::Opening ?
        BetaDamMotion::Ease(0.f,d.settle,t) : 1.f;
    return uint8(volume*(d.rotorStart+(d.rotorEnd-d.rotorStart)*settle)+.5f);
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
    const auto& d=BetaDamScene::Plan();
    return BetaDamScene::scene.input.retreating ? d.retreat.c_str() : d.prompt.c_str();
}
