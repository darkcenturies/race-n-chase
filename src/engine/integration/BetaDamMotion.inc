// Scene doubles only. The physical player and mission actors keep their own
// associations, callbacks and velocity. All times below are seconds.
#include "AnimBlendAssociation.h"
#include "AnimBlendClumpData.h"
#include "AnimManager.h"
#include "CutsceneMgr.h"
#include "Directory.h"
#include "FileMgr.h"
#include "RpAnimBlend.h"
#ifdef MODLOADER
#include "modloader.h"
#endif
#include "ModData.h"
#include <cmath>
#include <cstring>
#include <vector>

namespace BetaDamMotion {
enum Beat { Approach, Decide, Shoot, Spare };
struct PerformanceData {
    std::string source, leadRole, rivalRole, captiveRole;
    std::string turn, walkFemale, walkPlayer, idle, walkCop, aim, hurt, fall, surrender, idleFemale, cower, tired;
    float walkStart, walkSeconds, walkDistance, startFemale, departFemale, startMale, turnMale, adjustMale, departMale;
    float speedFemale, speedMale, strideFemale, strideMale;
    float ramp, witnessHeading, witnessTurn, leadTurn, exitHeading, acceleration,
          pivotBlendIn, pivotBlendOut, kneeFrame, fps, kneeNext, pivotWeight,
          cyclePhase, femaleFrames, maleFrames, cycleBlend;
    float stopStart, stopEnd, idlePeriod, copPhase, copStrides, copPeriod,
          copSeconds, copIdle, copAim, copBreath, copRate, copRaiseStart,
          copRaiseEnd, copLean;
    float breathing, glancing, recoilPeak, recoilEnd, spareStart, spareEnd,
          shootStart, shootEnd, aimStart, aimEnd, leadSample, leadSpan,
          leadStart, leadEnd, strideStart, strideFull, strideFade, strideEnd,
          plantTime, aimTime, aimSway, aimKick, aimLean, releaseSample,
          releaseSpan, releaseStart, releaseEnd, aimHead;
    float woundIdle, hurtStart, hurtSpan, hurtEnd, downStart, downEnd,
          fallSpan, fallStart, fallBack, kneeLift, resolveTime, riseStart,
          riseEnd, gestureSample, gestureSpan, gestureStart, gestureEnd, glance,
          leftWeight, leftStart, leftEnd, clutchTime, clutchSway, slumpStart,
          slumpEnd, woundedLean, woundedSway, slumpLean, woundedHead, slumpHead,
          woundedGaze, surrenderStart, surrenderEnd, handsTime, handsSway, handsHead;
    float witnessIdle, lookSample, lookSpan, lookStart, lookEnd, lookSway,
          lookBody, lookHead, flinchStart, flinchFull, flinchFade, flinchEnd,
          cowerSample, cowerSpan, cowerStart, cowerEnd, tiredPeriod, tiredWeight;
    bool valid;
};
static const PerformanceData& Motion()
{
    static const auto data=[]() -> PerformanceData {
        PerformanceData m{};
        bool clips=false, travel=false;
        unsigned seen=0;
        for (const auto& row : ModData::Rows("missions")) {
            if (row.empty()) continue;
            if (row[0]=="clips") {
                if (clips || row.size()!=17) return {};
                size_t index=1;
                for (auto* name : {&m.source,&m.leadRole,&m.rivalRole,&m.captiveRole,&m.turn,
                        &m.walkFemale,&m.walkPlayer,&m.idle,&m.walkCop,&m.aim,&m.hurt,&m.fall,
                        &m.surrender,&m.idleFemale,&m.cower,&m.tired}) {
                    *name=row[index++];
                    if (name->empty() || name->size()>23 || name->find_first_not_of(
                        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")!=std::string::npos) return {};
                }
                if (m.source.size()>19) return {};
                m.source+=".IFP";
                clips=true;
            } else if (row[0]=="travel") {
                if (travel || row.size()!=14) return {};
                size_t index=1;
                for (float* value : {&m.walkStart,&m.walkSeconds,&m.walkDistance,&m.startFemale,
                        &m.departFemale,&m.startMale,&m.turnMale,&m.adjustMale,&m.departMale,&m.speedFemale,
                        &m.speedMale,&m.strideFemale,&m.strideMale})
                    if (!ModData::Number(row[index++],*value) || *value<.01f || *value>120.f) return {};
                if (m.startFemale>=m.departFemale || m.startMale>=m.turnMale || m.turnMale>=m.adjustMale || m.adjustMale>=m.departMale) return {};
                travel=true;
            } else if (row[0]=="pose") {
                if (row.size()<3) return {};
                auto read=[&](unsigned group, std::initializer_list<float*> channels) {
                    if (row.size()!=channels.size()+2 || (seen & (1u<<group))) return false;
                    size_t i=2;
                    for (auto channel:channels)
                        if (!ModData::Number(row[i++],*channel) || *channel<.0001f || *channel>120.f) return false;
                    seen |= 1u<<group;
                    return true;
                };
                if (row[1]=="turn") {
                    if (!read(0, {&m.ramp, &m.witnessHeading, &m.witnessTurn, &m.leadTurn, &m.exitHeading,
                        &m.acceleration, &m.pivotBlendIn, &m.pivotBlendOut, &m.kneeFrame, &m.fps,
                        &m.kneeNext, &m.pivotWeight, &m.cyclePhase, &m.femaleFrames, &m.maleFrames,
                        &m.cycleBlend})) return {};
                }
                else if (row[1]=="officer") {
                    if (!read(1, {&m.stopStart, &m.stopEnd, &m.idlePeriod, &m.copPhase, &m.copStrides,
                        &m.copPeriod, &m.copSeconds, &m.copIdle, &m.copAim, &m.copBreath,
                        &m.copRate, &m.copRaiseStart, &m.copRaiseEnd, &m.copLean})) return {};
                }
                else if (row[1]=="lead") {
                    if (!read(2, {&m.breathing, &m.glancing, &m.recoilPeak, &m.recoilEnd, &m.spareStart,
                        &m.spareEnd, &m.shootStart, &m.shootEnd, &m.aimStart, &m.aimEnd,
                        &m.leadSample, &m.leadSpan, &m.leadStart, &m.leadEnd, &m.strideStart,
                        &m.strideFull, &m.strideFade, &m.strideEnd, &m.plantTime, &m.aimTime,
                        &m.aimSway, &m.aimKick, &m.aimLean, &m.releaseSample, &m.releaseSpan,
                        &m.releaseStart, &m.releaseEnd, &m.aimHead})) return {};
                }
                else if (row[1]=="wounded") {
                    if (!read(3, {&m.woundIdle, &m.hurtStart, &m.hurtSpan, &m.hurtEnd, &m.downStart,
                        &m.downEnd, &m.fallSpan, &m.fallStart, &m.fallBack, &m.kneeLift,
                        &m.resolveTime, &m.riseStart, &m.riseEnd, &m.gestureSample, &m.gestureSpan,
                        &m.gestureStart, &m.gestureEnd, &m.glance, &m.leftWeight, &m.leftStart,
                        &m.leftEnd, &m.clutchTime, &m.clutchSway, &m.slumpStart, &m.slumpEnd,
                        &m.woundedLean, &m.woundedSway, &m.slumpLean, &m.woundedHead, &m.slumpHead,
                        &m.woundedGaze, &m.surrenderStart, &m.surrenderEnd, &m.handsTime, &m.handsSway,
                        &m.handsHead})) return {};
                }
                else if (row[1]=="witness") {
                    if (!read(4, {&m.witnessIdle, &m.lookSample, &m.lookSpan, &m.lookStart, &m.lookEnd,
                        &m.lookSway, &m.lookBody, &m.lookHead, &m.flinchStart, &m.flinchFull,
                        &m.flinchFade, &m.flinchEnd, &m.cowerSample, &m.cowerSpan, &m.cowerStart,
                        &m.cowerEnd, &m.tiredPeriod, &m.tiredWeight})) return {};
                }
                else return {};
            }
        }
        // Reject incomplete tracks, reversed fades, invalid frame spans and unsafe blend weights.
        if (seen!=31 || m.ramp>=.5f || m.pivotBlendIn>=m.pivotBlendOut || m.pivotBlendOut>=1 ||
            m.kneeFrame+1!=m.kneeNext || m.kneeNext>m.fps || m.fps<1 || m.cyclePhase>=1 ||
            m.pivotWeight>1 || m.stopStart>=m.stopEnd || m.copRaiseStart>=m.copRaiseEnd ||
            m.recoilPeak>=m.recoilEnd || m.spareStart>=m.spareEnd || m.shootStart>=m.shootEnd ||
            m.aimStart>=m.aimEnd || m.leadStart>=m.leadEnd || m.strideStart>=m.strideFull ||
            m.strideFull>m.strideFade || m.strideFade>=m.strideEnd || m.releaseStart>=m.releaseEnd ||
            m.downStart>=m.downEnd || m.riseStart>=m.riseEnd || m.gestureStart>=m.gestureEnd ||
            m.leftWeight>1 || m.leftStart>=m.leftEnd || m.slumpStart>=m.slumpEnd ||
            m.surrenderStart>=m.surrenderEnd || m.lookStart>=m.lookEnd || m.lookBody>1 || m.lookHead>1 ||
            m.flinchStart>=m.flinchFull || m.flinchFull>m.flinchFade || m.flinchFade>=m.flinchEnd ||
            m.cowerStart>=m.cowerEnd || m.tiredWeight>1 || m.resolveTime>1 || m.fallBack>5 || m.kneeLift>5 ||
            m.aimTime<m.aimSway+m.aimKick || m.copAim<m.copBreath || m.clutchTime<m.clutchSway ||
            m.handsTime<m.handsSway) return {};
        m.valid=clips && travel;
        return m;
    }();
    return data;
}
enum Bone { Waist, ThighL, ShinL, FootL, ThighR, ShinR, FootR, Mid, Torso, Head,
            ArmR, ElbowR, HandR, ArmL, ElbowL, HandL, Count };
static const char* const names[] = {
    "Swaist","Supperlegl","Slowerlegl","Sfootl","Supperlegr","Slowerlegr","Sfootr",
    "Smid","Storso","Shead","Supperarmr","Slowerarmr","Srhand","Supperarml","Slowerarml","Slhand"
};
static int BoneIndex(const char* name) {
    for (int i=0; i<Count; ++i) if (!strcasecmp(name,names[i])) return i;
    return -1;
}

static float Unit(float x) { return x < 0.f ? 0.f : x > 1.f ? 1.f : x; }
static float Ease(float a, float b, float t) {
    float x=Unit((t-a)/(b-a));
    return x*x*(3.f-2.f*x);
}
static CQuaternion Mix(CQuaternion a, CQuaternion b, float u) {
    if (DotProduct(a,b)<0.f) b=-b;
    CQuaternion q=a*(1.f-u)+b*u;
    q.Normalise();
    return q;
}

// Keep only rotations from the three local mansion performances. Never
// install a block on the cutscene stack or carry over world-space staging.
struct Slice {
    const unsigned char* p;
    size_t n;
    uint32 Word(size_t at) const {
        uint32 v=0;
        if (at<=n && n-at>=4) std::memcpy(&v,p+at,4);
        return v;
    }
    bool Take(const char* tag, Slice& part) {
        if (n<8 || std::memcmp(p,tag,4)) return false;
        const size_t size=Word(4);
        if (size>n-8) return false;
        size_t used=8+((size+3)&~size_t(3));
        if (used>n) return false;
        part={p+8,size};
        p+=used;
        n-=used;
        return true;
    }
    const char* Name() const {
        return std::memchr(p,0,n<24?n:24) ? reinterpret_cast<const char*>(p) : "";
    }
};
struct Sample { CQuaternion q; float time; };
struct Actor {
    std::vector<Sample> take[Count];
    CAnimBlendHierarchy output;
    bool Import(Slice group) {
        Slice info, channel, anim, keys;
        if (!group.Take("INFO",info) || info.Word(0)!=Count) return false;
        for (int i=0; i<Count; ++i) {
            if (!group.Take("CPAN",channel) || !channel.Take("ANIM",anim) || anim.n<32) return false;
            const int j=BoneIndex(anim.Name());
            if (j<Mid) continue;
            const uint32 count=anim.Word(28);
            if (!take[j].empty() || count<2 || count>4096 ||
                !channel.Take("KR00",keys) || keys.n!=count*20) return false;
            for (uint32 k=0; k<count; ++k) {
                float v[5];
                std::memcpy(v,keys.p+20*k,20);
                CQuaternion q(-v[0],-v[1],-v[2],v[3]);
                const float length=q.MagnitudeSqr();
                if (!(length>.98f && length<1.02f && v[4]>=0.f && v[4]<300.f) ||
                    (k && v[4]<=take[j].back().time)) return false;
                take[j].push_back({q,v[4]});
            }
        }
        for (int j=Mid; j<Count; ++j) if (take[j].empty()) return false;
        return true;
    }
    void ClearTake() {
        for (auto& track:take) std::vector<Sample>().swap(track);
    }
};
static Actor lead, captive, rival, officer;
static float holdClock;
static void Unload() {
    // Called after the doubles and their animation associations are gone.
    for (auto* a:{&lead,&captive,&rival,&officer}) {
        a->ClearTake();
        a->output.Shutdown();
        a->output.sequences=nullptr;
    }
}
static bool ReadTakes(Slice file) {
    Slice pack, info, name, group;
    if (!file.Take("ANPK",pack) || !pack.Take("INFO",info) || info.Word(0)>32) return false;
    for (uint32 i=0; i<info.Word(0); ++i) {
        if (!pack.Take("NAME",name) || !pack.Take("DGAN",group)) return false;
        const char* n=name.Name();
        Actor* a=!strcasecmp(n,Motion().leadRole.c_str()) ? &lead : !strcasecmp(n,Motion().rivalRole.c_str()) ? &rival :
                 !strcasecmp(n,Motion().captiveRole.c_str()) ? &captive : nullptr;
        if (a && !a->Import(group)) return false;
    }
    return !lead.take[Head].empty() && !rival.take[Head].empty() && !captive.take[Head].empty();
}
static bool Load(float opening) {
    holdClock=opening;
    uint32 offset, size;
    auto* directory=CCutsceneMgr::ms_pCutsceneDir;
    if (!directory || !directory->FindItem(Motion().source.c_str(),offset,size) ||
        !size || size>2048 || offset>0xFFFFF) return false;
    const char* path="ANIM\\CUTS.IMG";
#ifdef MODLOADER
    path=ModLoader_GetCdStreamPath_Unsafe(path);
#endif
    const int file=path ? CFileMgr::OpenFile(path,"rb") : 0;
    if (!file) return false;
    std::vector<unsigned char> data(size*2048);
    bool read=!CFileMgr::Seek(file,int(offset*2048),SEEK_SET) &&
              CFileMgr::Read(file,reinterpret_cast<char*>(data.data()),data.size())==data.size();
    CFileMgr::CloseFile(file);
    if (read && ReadTakes({data.data(),data.size()})) return true;
    for (auto* a:{&lead,&captive,&rival}) a->ClearTake();
    return false;
}

struct Body {
    CVector root = CVector(0,0,0);
    CQuaternion q[Count];
    Body() { for (auto& r:q) r=CQuaternion(0,0,0,1); }
    // Clock the local PED.IFP clips independently. Retain the vertical root
    // drop but remove forward travel unless the scene explicitly needs it.
    void Clip(const char* name, float t, float weight=1.f, int first=Waist, int end=Count) {
        if (weight<=0.f) return;
        auto* block=CAnimManager::GetAnimationBlock("ped");
        auto* h=block ? CAnimManager::GetAnimation(name,block) : nullptr;
        if (!h) return;
        CAnimManager::UncompressAnimation(h);
        for (int i=0; i<h->numSequences; ++i) {
            auto& seq=h->sequences[i];
            const int j=BoneIndex(seq.name);
            if (j<first || j>=end || !seq.numFrames) continue;
            int k=0;
            float local=t;
            while (k+1<seq.numFrames && local>seq.GetKeyFrame(k+1)->deltaTime)
                local-=seq.GetKeyFrame(++k)->deltaTime;
            auto* a=seq.GetKeyFrame(k);
            auto* b=k+1<seq.numFrames ? seq.GetKeyFrame(k+1) : a;
            float f=b->deltaTime>0.f ? Unit(local/b->deltaTime) : 0.f;
            q[j]=Mix(q[j],Mix(a->rotation,b->rotation,f),weight);
            if (j==Waist && seq.HasTranslation()) {
                auto off=static_cast<KeyFrameTrans*>(a)->translation*(1.f-f)+
                         static_cast<KeyFrameTrans*>(b)->translation*f;
                root=root*(1.f-weight)+off*weight;
            }
        }
    }
    void Performance(const Actor& actor, float t, float weight, int first=Mid, int end=Count) {
        if (weight<=0.f) return;
        for (int j=first; j<end; ++j) {
            const auto& track=actor.take[j];
            if (track.empty()) continue;
            size_t lo=0, hi=track.size()-1;
            while (hi-lo>1) {
                const size_t mid=(hi+lo)/2;
                if (track[mid].time<t) lo=mid; else hi=mid;
            }
            const auto& a=track[lo];
            const auto& b=track[hi];
            q[j]=Mix(q[j],Mix(a.q,b.q,Unit((t-a.time)/(b.time-a.time))),weight);
        }
    }
    void Lean(int j, float angle) {
        CQuaternion r;
        r.Multiply(q[j],CQuaternion(0,0,Sin(.5f*angle),Cos(.5f*angle)));
        q[j]=r;
    }
    void Apply(CPed* ped, Actor& actor) {
        if (!ped || !ped->GetClump() || !RpAnimBlendClumpIsInitialized(ped->GetClump())) return;
        RpClump* clump=ped->GetClump();
        auto& h=actor.output;
        if (!h.sequences) {
            h.numSequences=Count;
            h.totalLength=1.f;
            h.sequences=new CAnimBlendSequence[Count];
            for (int j=0; j<Count; ++j) {
                std::strcpy(h.sequences[j].name,names[j]);
                h.sequences[j].SetNumFrames(1,j==Waist);
            }
        }
        for (int j=0; j<Count; ++j) {
            auto* key=h.sequences[j].GetKeyFrame(0);
            key->rotation=q[j];
            key->deltaTime=0.f;
            if (j==Waist) static_cast<KeyFrameTrans*>(key)->translation=root;
        }
        auto* assoc=RpAnimBlendClumpGetFirstAssociation(clump);
        if (!assoc || assoc->hierarchy!=&h) {
            RpAnimBlendClumpRemoveAllAssociations(clump);
            assoc=new CAnimBlendAssociation;
            assoc->Init(clump,&h);
            assoc->animId=ANIM_STD_IDLE;
            (*RPANIMBLENDCLUMPDATA(clump))->link.Prepend(&assoc->link);
        }
        assoc->SetCurrentTime(0.f);
        RpAnimBlendClumpUpdateAnimations(clump,0.f);
    }
};

// Two measured player walking cycles, with a soft start and stop.
static float Advance(float t) {
    const auto& pose=Motion();
    float u=Unit((t-Motion().walkStart)/Motion().walkSeconds);
    const float r=pose.ramp;
    const float s=u<r ? u*u/(2.f*r) : u>1.f-r ? 1.f-r-(1.f-u)*(1.f-u)/(2.f*r) : u-r*.5f;
    return Motion().walkDistance*s/(1.f-r);
}
static float DepartureHeading(float t, bool female) {
    const auto& pose=Motion();
    if (female) return -pose.witnessHeading-pose.witnessTurn*Ease(Motion().startFemale,Motion().departFemale,t);
    return -HALFPI-pose.leadTurn*Ease(Motion().startMale,Motion().turnMale,t)+(HALFPI+pose.leadTurn-pose.exitHeading)*Ease(Motion().adjustMale,Motion().departMale,t);
}
static float DepartureDistance(float t, bool female) {
    const auto& pose=Motion();
    float elapsed=t-(female ? Motion().departFemale : Motion().departMale);
    if (elapsed<=0.f) return 0.f;
    const float ramp=pose.acceleration;
    return (female ? Motion().speedFemale : Motion().speedMale)*(elapsed<ramp ? elapsed*elapsed/(2.f*ramp) : elapsed-ramp*.5f);
}
static void Departure(Body& actor, float t, bool female) {
    const auto& pose=Motion();
    const float u=female ? Ease(Motion().startFemale,Motion().departFemale,t) : Ease(Motion().startMale,Motion().turnMale,t);
    if (u>0.f && u<1.f) {
        // The entity supplies the turn. Remove the recorded half-turn,
        // keeping its two steps and weight transfer.
        const float w=Ease(0.f,pose.pivotBlendIn,u)*(1.f-Ease(pose.pivotBlendOut,1.f,u));
        Body pivot;
        pivot.Clip(Motion().turn.c_str(),u);
        // The extra 0.746 s right-leg key in the PC turn briefly straightens
        // the raised knee. Sample across it between the two regular frames.
        if (u>pose.kneeFrame/pose.fps && u<pose.kneeNext/pose.fps) {
            pivot.Clip(Motion().turn.c_str(),pose.kneeFrame/pose.fps,1.f,ThighR,FootR);
            pivot.Clip(Motion().turn.c_str(),pose.kneeNext/pose.fps,u*pose.fps-pose.kneeFrame,ThighR,FootR);
        }
        CQuaternion hips;
        hips.Multiply(CQuaternion(0,0,Sin(HALFPI*u),Cos(HALFPI*u)),pivot.q[Waist]);
        actor.q[Waist]=Mix(actor.q[Waist],hips,w);
        for (int j=ThighL; j<Count; ++j) actor.q[j]=Mix(actor.q[j],pivot.q[j],w);
        const float yaw=(female ? pose.witnessTurn : pose.leadTurn)*u;
        const auto& p=pivot.root;
        actor.root=actor.root*(1.f-w)+CVector(Cos(yaw)*p.x-Sin(yaw)*p.y,
                   Sin(yaw)*p.x+Cos(yaw)*p.y,p.z)*(pose.pivotWeight*w);
    }
    const float d=DepartureDistance(t,female);
    if (d>0.f) {
        // Measured metres per stride and corresponding native cycle times.
        const float cycle=std::fmod(d/(female ? Motion().strideFemale : Motion().strideMale)+pose.cyclePhase,1.f);
        actor.Clip(female ? Motion().walkFemale.c_str() : Motion().walkPlayer.c_str(),
                   cycle*((female ? pose.femaleFrames : pose.maleFrames)/pose.fps),Ease(0.f,pose.cycleBlend,d));
        actor.root.y=0.f;
    }
}
static void Officer(CPed* ped, float seconds) {
    const auto& pose=Motion();
    Body cop;
    const float stop=Ease(pose.stopStart,pose.stopEnd,seconds);
    cop.Clip(Motion().idle.c_str(),std::fmod(seconds,pose.idlePeriod));
    cop.Clip(Motion().walkCop.c_str(),std::fmod(pose.copPhase+seconds*(pose.copStrides*pose.copPeriod/pose.copSeconds),pose.copPeriod),1.f-stop);
    cop.Clip(Motion().idle.c_str(),pose.copIdle,stop,Waist,Mid);
    cop.root.y=0.f;
    cop.Clip(Motion().aim.c_str(),pose.copAim+pose.copBreath*Sin(pose.copRate*seconds),Ease(pose.copRaiseStart,pose.copRaiseEnd,seconds),Mid);
    cop.Lean(Mid,pose.copLean*stop);
    cop.Apply(ped,officer);
}
static void Pose(CPed* player, CPed* antagonist, CPed* hostage, Beat beat, float seconds, float opening, float gun) {
    const auto& pose=Motion();
    if (beat==Decide) holdClock=opening+seconds;
    const bool shoot=beat==Shoot, spare=beat==Spare;
    const float t=beat==Approach ? seconds : holdClock+(beat==Decide ? 0.f : seconds);
    const float out=shoot || spare ? seconds : 0.f;
    const float breath=Sin(pose.breathing*t), gaze=Sin(pose.glancing*t);
    const float recoil=shoot ? Ease(gun,gun+pose.recoilPeak,out)*(1.f-Ease(gun+pose.recoilPeak,gun+pose.recoilEnd,out)) : 0.f;
    const float release=spare ? Ease(pose.spareStart,pose.spareEnd,out) : Ease(pose.shootStart,pose.shootEnd,out);
    const float aim=Ease(pose.aimStart,pose.aimEnd,t)*(1.f-release);

    Body shooter;
    shooter.Clip(Motion().idle.c_str(),std::fmod(t,pose.idlePeriod));
    shooter.Performance(lead,pose.leadSample+pose.leadSpan*Ease(pose.leadStart,pose.leadEnd,t),1.f);
    const float stride=Ease(pose.strideStart,pose.strideFull,t)*(1.f-Ease(pose.strideFade,pose.strideEnd,t));
    shooter.Clip(Motion().walkPlayer.c_str(),std::fmod(Advance(t)/Motion().strideMale,1.f)*(pose.maleFrames/pose.fps),stride);
    // Plant the hips before aiming. Cycling the idle here sweeps the muzzle
    // across the target even when the arm pose itself is held.
    shooter.Clip(Motion().idle.c_str(),pose.plantTime,aim,Waist,Mid);
    shooter.root.y=0.f;
    shooter.Clip(Motion().aim.c_str(),pose.aimTime+pose.aimSway*breath-pose.aimKick*recoil,aim,Mid);
    shooter.Lean(Mid,pose.aimLean*aim);
    shooter.Performance(lead,pose.releaseSample+pose.releaseSpan*Ease(pose.releaseStart,pose.releaseEnd,out),release);
    shooter.Lean(Head,pose.aimHead*aim);
    if (spare) Departure(shooter,out,false);
    shooter.Apply(player,lead);

    // Clutch the wound as the knees buckle. Hold the planted knees under a
    // separate upper-body performance so an indefinite decision stays alive.
    Body wounded;
    wounded.Clip(Motion().idle.c_str(),pose.woundIdle);
    wounded.Clip(Motion().hurt.c_str(),pose.hurtStart+pose.hurtSpan*Ease(0.f,pose.hurtEnd,t),1.f,Mid);
    const float down=Ease(pose.downStart,pose.downEnd,t);
    const float fall=shoot ? Unit((out-gun)/pose.fallSpan) : 0.f;
    wounded.Clip(Motion().fall.c_str(),pose.fallStart*down+pose.fallSpan*fall,down,Waist,Mid);
    wounded.root.y=fall>0.f ? wounded.root.y-pose.fallBack : 0.f;
    wounded.root.z+=pose.kneeLift*down;
    const float resolve=Ease(0.f,pose.resolveTime,fall);
    const float up=Ease(pose.riseStart,pose.riseEnd,t);
    const float gesture=pose.gestureSample+pose.gestureSpan*Ease(pose.gestureStart,pose.gestureEnd,t)+pose.glance*gaze;
    wounded.Performance(rival,gesture,up,Mid,ArmR);
    wounded.Performance(rival,gesture,pose.leftWeight*up*(1.f-Ease(pose.leftStart,pose.leftEnd,t)),ArmL);
    wounded.Clip(Motion().hurt.c_str(),pose.clutchTime+pose.clutchSway*breath,up,ArmR,ArmL);
    const float slump=spare ? Ease(pose.slumpStart,pose.slumpEnd,out) : 0.f;
    wounded.Lean(Mid,pose.woundedLean+pose.woundedSway*breath+pose.slumpLean*slump);
    wounded.Lean(Head,-pose.woundedHead*up+pose.slumpHead*slump+pose.woundedGaze*gaze);
    if (spare) {
        const float surrender=Ease(pose.surrenderStart,pose.surrenderEnd,out);
        wounded.Clip(Motion().surrender.c_str(),pose.handsTime+pose.handsSway*breath,surrender,Mid);
        wounded.Lean(Head,pose.handsHead*surrender);
    }
    if (shoot) wounded.Clip(Motion().fall.c_str(),pose.fallStart+pose.fallSpan*fall,resolve,Mid);
    wounded.Apply(antagonist,rival);

    Body witness;
    witness.Clip(Motion().idleFemale.c_str(),std::fmod(t,pose.witnessIdle));
    witness.root.y=0.f;
    // In the source take guards hold her by the arms. After the rescue
    // retain her glances and recoil, with her own free-standing arms.
    const float look=pose.lookSample+pose.lookSpan*Ease(pose.lookStart,pose.lookEnd,t)+pose.lookSway*gaze;
    witness.Performance(captive,look,pose.lookBody,Mid,Head);
    witness.Performance(captive,look,pose.lookHead,Head,ArmR);
    if (shoot) {
        const float flinch=Ease(pose.flinchStart,pose.flinchFull,out)*(1.f-Ease(pose.flinchFade,pose.flinchEnd,out));
        witness.Clip(Motion().cower.c_str(),pose.cowerSample+pose.cowerSpan*Ease(pose.cowerStart,pose.cowerEnd,out),flinch,Mid);
    }
    witness.Clip(Motion().tired.c_str(),std::fmod(t,pose.tiredPeriod),pose.tiredWeight*release,Mid);
    if (spare) Departure(witness,out,true);
    witness.Apply(hostage,captive);
}
} // namespace BetaDamMotion
