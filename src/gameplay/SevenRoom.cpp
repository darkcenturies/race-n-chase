#include "common.h"
#include "SevenRoom.h"
#include "Re3ModApi.h"
#include "CollectionFeatures.h"
#include "CivilianPed.h"
#include "PlayerPed.h"
#include "PlayerInfo.h"
#include "ModelInfo.h"
#include "Pools.h"
#include "Streaming.h"
#include "World.h"
#include "Zones.h"
#include "ColPoint.h"
#include "Script.h"
#include "CutsceneMgr.h"
#include "Replay.h"
#include "Pad.h"
#include "Timer.h"
#include "Frontend.h"
#include "Camera.h"
#include "AnimManager.h"
#include "AnimBlendAssociation.h"
#include "RpAnimBlend.h"
#include "PointLights.h"
#include "Coronas.h"
#include "Shadows.h"
#include "Sprite.h"
#include "AudioManager.h"
#include "AudioScriptObject.h"
#include "DMAudio.h"
#include "sampman.h"
#ifdef AUDIO_OAL
#include <AL/al.h>
#include <AL/alc.h>
#include "oal/oal_utils.h"
#include "RoomRecord.h"

// The PC sample manager owns these until a bank reload or audio shutdown.
extern uintptr nSampleBankMemoryStartAddress[MAX_SFX_BANKS];
extern int32 nSampleBankSize[MAX_SFX_BANKS];
#endif
#ifdef EX_PHOTO_MODE
#include "PhotoMode.h"
#endif
#include <algorithm>
#include <array>
#include <initializer_list>
#include <type_traits>
#include "ModData.h"
#include <cstring>
#include <vector>

// Owned by CParticle. Read the current texture after any live TXD reload.
extern RwTexture *gpCollisionSmokeTex, *gpPointlightTex;

namespace SevenRoom {
namespace {
constexpr int maxPuffsPerSide = 128;
struct Line { int beat, actor, sample; };
struct Scene : RoomData {
    std::string model;
    CVector origin, speaker, probe, booth, front, rear;
    bool dance[10]{};
    std::vector<Line> lines;
};
Scene ReadRoom()
{
    Scene data{};
    int people = 0, lights = 0;
    bool booth = false, beats = false, bounds = false;
    bool sweep = false, haze = false, beam = false, palette = false;
    for (const auto& r : ModData::Rows("room")) {
        auto number = [&](int i, float& f) { return ModData::Number(r[i], f) && std::abs(f) < 10000; };
        auto vector = [&](int i, CVector& v) { return number(i,v.x) && number(i+1,v.y) && number(i+2,v.z); };
        auto flag = [&](int i, bool& f) { f = r[i] == "1"; return f || r[i] == "0"; };
        auto settings = [&](int& count, int limit, std::initializer_list<float*> fields) {
            if (r.size()!=fields.size()+2 || !ModData::Integer(r[1],count) || count<=0 || count>limit) return false;
            int i=2;
            for (float* field : fields) if (!number(i++,*field)) return false;
            return true;
        };
        if (r[0]=="sweep" && !sweep) {
            auto& s=data.sweep;
            if (!settings(s.periodMs,3600000,{&s.beats,&s.phaseStep,&s.xBias,&s.xRange,&s.yOffset,&s.yRange,&s.yRate,
                    &s.base,&s.wave,&s.rate,&s.stagger,&s.ripple,&s.rippleRate,&s.accent,
                    &s.speed[0],&s.speed[1],&s.speed[2],&s.speed[3]}) || s.beats<1) return {};
            sweep=true;
        } else if (r[0]=="haze" && !haze) {
            auto& h=data.haze;
            if (!settings(h.count,maxPuffsPerSide,{&h.lifetime,&h.phase,&h.turn,&h.bias,&h.reach,&h.decay,
                    &h.density,&h.contrast,&h.delay,&h.x,&h.drift,&h.y,&h.depth,&h.travel,&h.sway,
                    &h.z,&h.rise,&h.lift,&h.width,&h.growth,&h.exponent}) ||
                h.lifetime<.001f || h.phase<0 || h.decay<0 || h.width<=0 || h.growth<0 || h.exponent<=0) return {};
            haze=true;
        } else if (r[0]=="beam" && !beam) {
            auto& b=data.beam;
            if (!settings(b.samples,256,{&b.target,&b.spread,&b.attenuation,&b.radius,&b.nearClip,
                    &b.opacity,&b.halo,&b.distance,&b.height,&b.range,&b.projection,&b.gain,&b.length,&b.width,&b.depth}) ||
                b.spread<0 || b.radius<=0 || b.nearClip<=0 || b.halo<=0 || b.distance<=0 || b.range<=0) return {};
            beam=true;
        } else if (r[0]=="palette" && r.size()==19 && !palette) {
            int i=1;
            for (auto* colors : {data.lampColors,data.beamColors,data.hazeColors})
                for (int j=0; j<2; ++j)
                    for (auto* channel : {&colors[j].r,&colors[j].g,&colors[j].b}) {
                        int value;
                        if (!ModData::Integer(r[i++],value) || value<0 || value>255) return {};
                        *channel=uint8(value);
                    }
            palette=true;
        } else if (r[0] == "site" && r.size() == 11 && data.model.empty()) {
            if (r[1].empty() || r[1].size() > 23 || !vector(2,data.origin) ||
                !vector(5,data.speaker) || !vector(8,data.probe)) return {};
            data.model = r[1];
        } else if (r[0] == "booth" && r.size() == 10 && !booth) {
            if (!vector(1,data.booth) || !vector(4,data.front) || !vector(7,data.rear)) return {};
            booth = true;
        } else if (r[0] == "beats" && r.size() == 7 && !beats) {
            for (int i=0; i<6; ++i)
                if (!ModData::Integer(r[i+1], data.attacks[i]) || data.attacks[i] < 0 ||
                    data.attacks[i] > clubFrames || (i && data.attacks[i] <= data.attacks[i-1])) return {};
            if (data.attacks[5] < clubFrames/2) return {};
            beats = true;
        } else if (r[0] == "bounds" && r.size() == 5 && !bounds) {
            for (int i=0; i<4; ++i) if (!number(i+1,data.bounds[i])) return {};
            if (data.bounds[0]<=0 || data.bounds[1]>=data.bounds[2] || data.bounds[3]<=0) return {};
            bounds = true;
        } else if (r[0] == "actor" && r.size() == 10 && people < 10) {
            auto& a = data.cast[people];
            if (!ModData::Integer(r[1],a.model) || a.model < 0 || a.model >= MODELINFOSIZE ||
                r[2].empty() || r[2].size()>23 || !number(3,a.x) || !number(4,a.y) ||
                !number(5,a.z) || !number(6,a.heading) || !number(7,a.phase) ||
                !flag(8,a.chat) || !flag(9,data.dance[people])) return {};
            a.name = r[2].c_str();
            ++people;
        } else if (r[0] == "lens" && r.size() == 5 && lights < 4) {
            auto& l = data.lenses[lights++];
            if (!number(1,l.x) || !number(2,l.y) || !number(3,l.z) || !flag(4,l.red)) return {};
#ifdef AUDIO_OAL
        } else if (r[0] == "voice" && r.size() == 4 && data.lines.size() < 128) {
            Line l{};
            if (!ModData::Integer(r[1],l.beat) || !ModData::Integer(r[2],l.actor) ||
                !ModData::Integer(r[3],l.sample) || l.actor<0 || l.actor>=10 ||
                l.sample < 0 || l.sample >= TOTAL_AUDIO_SAMPLES) return {};
            data.lines.push_back(l);
#else
        } else if (r[0] == "voice") { continue;
#endif
        } else return {};
    }
    data.effects = sweep && haze && beam && palette;
    data.valid = !data.model.empty() && people == 10 && lights == 4 && booth && beats && bounds;
    return data;
}
const Scene& Site() { static const Scene scene = ReadRoom(); return scene; }

bool active = false;
bool render = false;
uint32 lastAttempt = 0;
float time = 0;
float sweepTime = 0, pulse = 0;
int lastCue = -1;

struct Actor {
    int handle = -1;
    CPed* pointer = nullptr;
    bool requested = false;

    CPed* Owned(int model) const
    {
        const auto* pool = CPools::GetPedPool();
        if (!pool || handle < 0 || (handle >> 8) >= pool->GetSize()) return nullptr;
        auto* p = CPools::GetPed(handle);
        // A mission or the vehicle AI may have taken responsibility.
        return p && p == pointer && p->GetModelIndex() == model &&
            p->CharCreatedBy == RANDOM_CHAR && !p->bInVehicle &&
            CWorld::Players[CWorld::PlayerInFocus].m_pHooker != p ? p : nullptr;
    }
};
std::array<Actor, std::extent_v<decltype(RoomData::cast)>> actors;

#ifdef AUDIO_OAL
// Only the short loop belonging to this address. Keep the script's object
// and its save handle intact, including when a mission takes over the club.
bool ClubSpeaker(const cAudioScriptObject* p)
{
    return p && p->AudioId == SCRIPT_SOUND_STRIP_CLUB_LOOP_2_S &&
        (p->Posn - Site().speaker).MagnitudeSqr() < .01f &&
        AudioManager.GetEntityPointer(p->AudioEntity) == p;
}

// Fall back to the original emitter's mono loop in the resident PC bank.
// The sample manager exposes lengths in frames. Decline a changed layout.
const void* LocalLoop()
{
    if (SampleManager.IsSampleBankLoaded(SFX_BANK_0) != LOADING_STATUS_LOADED ||
        !nSampleBankMemoryStartAddress[SFX_BANK_0] || BankStartOffset[SFX_BANK_0] != SAMPLEBANK_START ||
        BankStartOffset[SFX_BANK_PED_COMMENTS] != SAMPLEBANK_MAX ||
        SampleManager.GetSampleLength(SFX_STRIP_CLUB_2) != clubFrames ||
        SampleManager.GetSampleBaseFrequency(SFX_STRIP_CLUB_2) != 6000 ||
        nSampleBankSize[SFX_BANK_0] <= 0) return nullptr;
    uint64 bytes = 0, offset = 0;
    for (uint32 i = SAMPLEBANK_START; i < SAMPLEBANK_MAX; ++i) {
        if (i == SFX_STRIP_CLUB_2) offset = bytes;
        bytes += uint64(SampleManager.GetSampleLength(i))*sizeof(int16);
    }
    if (bytes != uint64(nSampleBankSize[SFX_BANK_0])) return nullptr;
    return reinterpret_cast<const void*>(nSampleBankMemoryStartAddress[SFX_BANK_0] + offset);
}

struct Deck {
    ALCcontext* context = nullptr;
    uintptr bank = 0;
    ALuint source = 0, buffer = 0, filter = 0;
    int handle = -1, entity = -1;
    int frames = 0, previous = 0, beats = 0;
    uint32 failedAt = 0;
    float lastInside = -1;
    bool record = false;

    cAudioScriptObject* Speaker() const
    {
        auto* pool = CPools::GetAudioScriptObjectPool();
        if (!pool || handle < 0 || (handle >> 8) >= pool->GetSize()) return nullptr;
        auto* p = pool->GetAt(handle);
        return ClubSpeaker(p) && p->AudioEntity == entity ? p : nullptr;
    }

    void MuteSpeaker()
    {
        auto* pool = CPools::GetAudioScriptObjectPool();
        if (!pool || Speaker()) return;
        for (int i = 0; i < pool->GetSize(); ++i) {
            auto* p = pool->GetSlot(i);
            if (!ClubSpeaker(p) || !DMAudio.GetEntityStatus(p->AudioEntity)) continue;
            handle = pool->GetIndex(p);
            entity = p->AudioEntity;
            DMAudio.SetEntityStatus(entity, false);
            break;
        }
    }

    void Stop()
    {
        if (Speaker()) DMAudio.SetEntityStatus(entity, true);
        if (context && context == alcGetCurrentContext()) {
            if (source) {
                alSourceStop(source);
                alDeleteSources(1, &source);
            }
            if (filter && alDeleteFilters) alDeleteFilters(1, &filter);
            if (buffer) alDeleteBuffers(1, &buffer);
        }
        *this = {};
    }

    void Pause()
    {
        if (source && context == alcGetCurrentContext()) alSourcePause(source);
    }

    bool Start()
    {
        // Use the player's installed recording. Never replace the radio,
        // reserve a game mixer channel, or write decoded audio to disk.
        context = alcGetCurrentContext();
        bank = nSampleBankMemoryStartAddress[SFX_BANK_0];
        alGenSources(1, &source);
        if (!source) return false;
        alGenBuffers(1, &buffer);
        if (!buffer) return false;
        std::vector<short> mono;
        record = RoomRecord::Read("audio/FLASH.wav", 36281404, 9924492, 2785502, mono);
        const void* pcm = record ? mono.data() : LocalLoop();
        frames = record ? int(mono.size()) : clubFrames;
        if (!pcm || !frames) return false;
        alBufferData(buffer, AL_FORMAT_MONO16, pcm, frames*2, record ? 16000 : 6000);
        alSourcei(source, AL_BUFFER, buffer);
        alSourcei(source, AL_SOURCE_RELATIVE, AL_TRUE);
        alSourcef(source, AL_ROLLOFF_FACTOR, 0);
        alSourcei(source, AL_LOOPING, AL_TRUE);
        alSourcef(source, AL_GAIN, 0);
        alSourcePlay(source);
        ALint state = 0;
        alGetSourcei(source, AL_SOURCE_STATE, &state);
        if (state != AL_PLAYING) return false;
        if (alGenFilters && alDeleteFilters && alFilteri && alFilterf &&
            alcIsExtensionPresent(alcGetContextsDevice(context), ALC_EXT_EFX_NAME))
            alGenFilters(1, &filter);
        return true;
    }

    void Mix(const CVector& at, float inside)
    {
        // Move the apparent source from the monitor shelf to the closest
        // threshold as the player steps out. The rear landing is 1.03 m up.
        const CVector booth = Site().booth;
        const CVector door = at.x > 0 ? Site().front : Site().rear;
        // Match AudioManager::TranslateEntity and SetChannel3DPosition.
        const auto relative = MultiplyInverse(TheCamera.GetMatrix(), Site().origin + door + (booth-door)*inside);
        alSource3f(source, AL_POSITION, -relative.x, relative.y, relative.z);
        const float room = .88f/(1 + .042f*(booth-at).Magnitude());
        const float street = (filter ? .46f : .19f)/(1 + .30f*(door-at).Magnitude());
        alSourcef(source, AL_GAIN, (street + (room-street)*inside)*
            std::clamp(CMenuManager::m_PrefsMusicVolume/127.f, 0.f, 1.f));
        if (filter && lastInside != inside) {
            SetEffectsLevel(filter, .015f + .985f*inside*inside);
            alSourcei(source, AL_DIRECT_FILTER, filter);
            lastInside = inside;
        }
    }

    bool Update(float& beat, float inside, const CVector& at)
    {
        if (!DMAudio.IsAudioInitialised() || !alcGetCurrentContext()) {
            if (context) Stop();
            return false;
        }
        if (context && (context != alcGetCurrentContext() || bank != nSampleBankMemoryStartAddress[SFX_BANK_0]))
            Stop();
        const uint32 now = CTimer::GetTimeInMilliseconds();
        if (!context && failedAt && now - failedAt < 5000) return false;
        if (!context && !Start()) {
            Stop();
            failedAt = now;
            return false;
        }
        ALint state = 0, frame = 0;
        alGetSourcei(source, AL_SOURCE_STATE, &state);
        if (state == AL_PAUSED) {
            alSourcePlay(source);
            alGetSourcei(source, AL_SOURCE_STATE, &state);
        }
        if (state != AL_PLAYING) {
            Stop();
            failedAt = now;
            return false;
        }
        MuteSpeaker();
        Mix(at, inside);
        alGetSourcei(source, AL_SAMPLE_OFFSET, &frame);
        // 960 beats is a common multiple of both loops, the lamps, the
        // standing idles and the dialogue schedule.
        if (frame < previous) beats = (beats + (record ? 192 : 10)) % 960;
        previous = frame;
        beat = beats + (record ? frame*192.f/frames : ClubBeat(frame));
        return true;
    }
} deck;
#endif

// Keep the lounge conversation and the bar exchange within their own
// groups. The cheers come from the crowd at the stage. Submit whole lines
// to III's ped queue so nearer or higher priority speech can win the slot.
void Talk(int beat, float inside)
{
    if (beat == lastCue) return;
    lastCue = beat;
    if (inside < .5f || !DMAudio.IsAudioInitialised() || !CMenuManager::m_PrefsSfxVolume) return;
    for (const auto& line : Site().lines) {
        if (line.beat != beat) continue;
        const int i = line.actor;
        auto* p = actors[i].Owned(Site().cast[i].model);
        if (!p || p->GetPedState() != PED_IDLE || AudioManager.GetEntityPointer(p->m_audioEntityId) != p ||
            SampleManager.GetSampleLength(line.sample) < 1200 ||
            SampleManager.GetSampleLength(line.sample) > PED_BLOCKSIZE / 2 ||
            SampleManager.GetSampleBaseFrequency(line.sample) != 12000) return;
        tPedComment voice{};
        voice.m_nSampleIndex = line.sample;
        voice.m_nEntityIndex = p->m_audioEntityId;
        voice.m_vecPos = p->GetPosition();
        voice.m_fDistance = (voice.m_vecPos - TheCamera.GetPosition()).Magnitude();
        if (voice.m_fDistance >= 16.f) return;
        const uint8 level = uint8((i == 6 ? 92 : 69)*inside);
        voice.m_nVolume = AudioManager.ComputeVolume(level, 16.f, voice.m_fDistance);
        voice.m_nLoadingTimeout = 2;
#if defined(EXTERNAL_3D_SOUND) && defined(FIX_BUGS)
        voice.m_nEmittingVolume = voice.m_nVolume;
#endif
        if (voice.m_nVolume) AudioManager.m_sPedComments.Add(&voice);
        return;
    }
}

void Show(uint32 now)
{
    const auto& cycle=Site().sweep;
    time = Site().effects ? (now % cycle.periodMs)*.001f : now*.001f;
    sweepTime = time;
    pulse = 0;
    const auto at = FindPlayerPed()->GetPosition() - Site().origin;
    const float inside = Inside(at.x, at.y, at.z);
    float beat = (now % 32000)*.002f;
#ifdef AUDIO_OAL
    if (deck.Update(beat, inside, at)) {
        if (beat < 0) beat += 960;
        if (Site().effects) sweepTime = std::fmod(beat,cycle.beats)*(cycle.periodMs*.001f/cycle.beats);
        pulse = std::cos(beat*tau);
        // The two performers and the guests facing the stage keep their
        // native standing animation. Leave reactions and the bar staff alone.
        for (int i = 0; i < int(actors.size()); ++i) {
            if (!Site().dance[i]) continue;
            auto* p = actors[i].Owned(Site().cast[i].model);
            if (!p || p->GetPedState() != PED_IDLE || !p->m_rwObject) continue;
            auto* idle = RpAnimBlendClumpGetAssociation(p->GetClump(), ANIM_STD_IDLE);
            if (idle && idle->hierarchy && idle->hierarchy->totalLength > 0 && idle->IsRepeating())
                idle->SetCurrentTime(idle->hierarchy->totalLength*std::fmod(beat*.25f + Site().cast[i].phase, 1.f));
        }
    }
#endif
    Talk(int(beat) % 64, inside);
}

void ReleaseRequest(size_t index)
{
    auto& owner = actors[index];
    if (!owner.requested) return;
    owner.requested = false;
    // Peds, unlike buildings, do not enter the streamer's discard list when
    // loaded. Only release requests we started, and never undo a later claim.
    const int id = Site().cast[index].model;
    auto* info = CModelInfo::GetModelInfo(id);
    if (info && info->GetModelType() == MITYPE_PED &&
        !_stricmp(info->GetModelName(), Site().cast[index].name) &&
        CStreaming::ms_aInfoForModel[id].m_flags == 0)
        CStreaming::SetModelIsDeletable(id);
}

void Clear()
{
#ifdef AUDIO_OAL
    deck.Stop();
#endif
    lastCue = -1;
    // Replay temporarily replaces the entire ped pool with its own snapshot.
    // During shutdown the restored original pool is torn down by the engine.
    if (active && !CReplay::IsPlayingBack()) {
        for (size_t i = 0; i < actors.size(); ++i) {
            ReleaseRequest(i);
            if (auto* p = actors[i].Owned(Site().cast[i].model)) {
                CWorld::Remove(p);
                delete p;
            }
        }
    }
    actors = {};
    active = render = false;
}

bool Classic()
{
    return Site().valid && CollectionFeatures::Enabled("GTA_COLLECTION_CLASSIC") &&
        !CollectionFeatures::IiiBeta() && !CollectionFeatures::BetaStory() &&
        !CollectionFeatures::IiiAlpha() && !CollectionFeatures::ForeverCampaign();
}

bool Playing()
{
    if (FrontEndMenuManager.m_bGameNotLoaded || CGame::playingIntro ||
        CWorld::bProcessCutsceneOnly || CCutsceneMgr::IsCutsceneProcessing() ||
        CTheScripts::IsPlayerOnAMission() || CReplay::IsPlayingBack() ||
        CWorld::Players[CWorld::PlayerInFocus].m_WBState != WBSTATE_PLAYING ||
        CPad::GetPad(0)->DisablePlayerControls) return false;
    auto* player = FindPlayerPed();
    return player && !player->DyingOrDead() && !player->bInVehicle;
}

// Check the actual collision owner at the expected height. A model slot can
// be reused by other maps and the room may be absent from a clean preset.
CEntity* Surface(float x, float y, float z)
{
    const auto at = Site().origin + CVector(x, y, z);
    CColPoint hit{};
    CEntity* owner = nullptr;
    if (!CWorld::ProcessVerticalLine(at + CVector(0,0,.25f), at.z - .12f,
            hit, owner, true, false, false, false, false, false, nullptr) ||
        !owner || !owner->IsBuilding() || !owner->bIsVisible ||
        std::abs(hit.point.z - at.z) > .04f) return nullptr;
    return owner;
}

CEntity* Room()
{
    const auto offset = FindPlayerPed()->GetPosition() - Site().origin;
    const float range = active ? 21.f : 16.f;
    if (std::abs(offset.z - 1.5f) > 3.f ||
        offset.x*offset.x + (offset.y-3)*(offset.y-3) > range*range) return nullptr;
    auto* room = Surface(Site().probe.x, Site().probe.y, Site().probe.z);
    if (!room || (room->GetPosition() - Site().origin).MagnitudeSqr() > .0025f) return nullptr;
    const int id = room->GetModelIndex();
    if (id < 0 || id >= MODELINFOSIZE || !CStreaming::HasModelLoaded(id)) return nullptr;
    auto* info = CModelInfo::GetModelInfo(id);
    if (!info || !info->IsSimple() || !info->GetRwObject() ||
        _stricmp(info->GetModelName(), Site().model.c_str())) return nullptr;
    return room;
}

void Populate(CEntity* room)
{
    auto* pool = CPools::GetPedPool();
    if (!pool || CStreaming::ms_disableStreaming) return;
    int available = pool->GetNoOfFreeSpaces() - 12;
    for (size_t i = 0; i < actors.size() && available > 0; ++i) {
        // A dead, fled or reclaimed actor stays gone until the next visit.
        if (actors[i].handle >= 0) continue;
        const Placement& s = Site().cast[i];
        auto* info = CModelInfo::GetModelInfo(s.model);
        if (!info || info->GetModelType() != MITYPE_PED ||
            _stricmp(info->GetModelName(), s.name)) continue;
        const auto type = static_cast<CPedModelInfo*>(info)->m_pedType;
        if (type != PEDTYPE_CIVMALE && type != PEDTYPE_CIVFEMALE &&
            (type != PEDTYPE_PROSTITUTE || CGame::noProstitutes)) continue;
        if (!CStreaming::HasModelLoaded(s.model)) {
            // No synchronisation stall or permanent model/texture claims.
            if (CStreaming::ms_numModelsRequested < 5 && CStreaming::IsObjectInCdImage(s.model) &&
                CStreaming::ms_aInfoForModel[s.model].m_loadState == STREAMSTATE_NOTLOADED) {
                CStreaming::RequestModel(s.model, 0);
                actors[i].requested = true;
            }
            continue;
        }
        ReleaseRequest(i);
        if (!info->GetRwObject() || Surface(s.x, s.y, s.z) != room) continue;
        const CVector at = Site().origin + CVector(s.x, s.y, s.z + FEET_OFFSET);
        if (CWorld::TestSphereAgainstWorld(at, .24f, nullptr, true, true, true, true, true, false))
            continue;
        auto* ped = new CCivilianPed(type, s.model);
        if (!ped) break;
        ped->SetPosition(at);
        ped->m_fRotationCur = ped->m_fRotationDest = DEGTORAD(s.heading);
        ped->SetHeading(ped->m_fRotationCur);
        ped->bKindaStayInSamePlace = true;
        ped->SetIdle();
        ped->m_nZoneLevel = CTheZones::GetLevelFromPosition(&ped->GetPosition());
        CWorld::Add(ped);
        actors[i] = {CPools::GetPedRef(ped), ped};
        --available;
        auto* idle = RpAnimBlendClumpGetAssociation(ped->GetClump(), ANIM_STD_IDLE);
        if (idle && idle->hierarchy && idle->hierarchy->totalLength > 0)
            idle->SetCurrentTime(idle->hierarchy->totalLength*s.phase);
    }
}

void Tick()
{
    if (!Classic()) {
        if (active) Clear();
        return;
    }
    bool paused = CTimer::GetIsPaused() || CReplay::IsPlayingBack() || FrontEndMenuManager.m_bMenuActive;
#ifdef EX_PHOTO_MODE
    paused = paused || CPhotoMode::IsPhotoModeEnabled();
#endif
    if (paused) {
#ifdef AUDIO_OAL
        if (active) deck.Pause();
#endif
        return;
    }
    auto* room = Playing() ? Room() : nullptr;
    if (!room) {
        if (active) Clear();
        return;
    }
    const uint32 now = CTimer::GetTimeInMilliseconds();
    Show(now);
    if (active && now - lastAttempt < 150) return;
    active = true;
    lastAttempt = now;
    Populate(room);
    // Alternate short native gestures. Keep the bartender's hands clear of
    // the taps and leave AI reactions, physics and idle stances intact.
    for (size_t i = 0; i < actors.size(); ++i) {
        if (!Site().cast[i].chat || std::fmod(sweepTime/6 + Site().cast[i].phase, 1.f) > .08f) continue;
        auto* p = actors[i].Owned(Site().cast[i].model);
        if (!p || p->GetPedState() != PED_IDLE || !p->m_rwObject ||
            RpAnimBlendClumpGetAssociation(p->GetClump(), ANIM_STD_CHAT)) continue;
        if (auto* chat = CAnimManager::BlendAnimation(p->GetClump(), ASSOCGRP_STD, ANIM_STD_CHAT, 4.f)) {
            chat->flags &= ~ASSOC_REPEAT;
            chat->flags |= ASSOC_FADEOUTWHENDONE | ASSOC_DELETEFADEDOUT;
        }
    }
}

uint8 Channel(float value) { return uint8(std::clamp(value,0.f,255.f)); }

void Light(int i)
{
    const auto& beam=Site().beam;
    const auto& lamp = Site().lenses[i];
    const auto aim = Sweep(i, sweepTime, pulse);
    const CVector source = Site().origin + CVector(lamp.x, lamp.y, lamp.z);
    const CVector target = Site().origin + CVector(aim.x, aim.y, beam.target);
    const auto [r,g,b] = Site().lampColors[lamp.red];
    const float gain = aim.power/255.f;
    CCoronas::RegisterCorona(0xC7500000u + i, r, g, b, Channel(beam.opacity*aim.power), source, beam.halo,
        beam.distance, CCoronas::TYPE_NORMAL, CCoronas::FLARE_NONE, CCoronas::REFLECTION_OFF,
        CCoronas::LOSCHECK_ON, CCoronas::STREAK_OFF, 0.f);
    CPointLights::AddLight(CPointLights::LIGHT_POINT, target + CVector(0,0,beam.height), CVector(0,0,0),
        beam.range, r*gain, g*gain, b*gain, CPointLights::FOG_NONE, false);
    // Project the native soft light onto the podium and the adjacent floor.
    // These are dynamic shadow entries and must be submitted per draw.
    if (gpShadowExplosionTex) {
        CVector above = target + CVector(0,0,beam.projection);
        const float k = beam.gain*aim.power;
        CShadows::StoreShadowToBeRendered(SHADOWTYPE_ADDITIVE, gpShadowExplosionTex, &above,
            0, beam.length, beam.width, 0, 255, Channel(r*k), Channel(g*k), Channel(b*k), beam.depth, false, 1);
    }
}
}

const RoomData& Data() { return Site(); }

void OnEvent(std::uint32_t event)
{
    if (event == RE3_MOD_PROCESS) Tick();
    if (event == RE3_MOD_GAME_SHUTDOWN && active) Clear();
    if (event != RE3_MOD_RENDER_WORLD) return;
    render = active && Classic() && Playing() && Room() && Site().effects;
    if (render)
        for (int i = 0; i < 4; ++i) Light(i);
}

// The native particle pass has enabled alpha blending and disabled depth writes.
// Borrow its two rasters only for this batch. The stock particle pool stays
// available for weather, damage and other world effects.
void DrawHaze()
{
    if (!render || !gpCollisionSmokeTex) return;
    struct CloudSprite { CVector point; float radius, depth; uint8 r, g, b, a; };
    const auto& beam=Site().beam;
    std::array<CloudSprite, 2*maxPuffsPerSide> sprites;
    int count = 0;
    for (int side = 0; side < 2; ++side) {
        const auto color=Site().hazeColors[side];
        for (int j = 0; j < Site().haze.count; ++j) {
            const auto p = Cloud(side, j, time);
            const CVector point = Site().origin + CVector(p.x, p.y, p.z);
            sprites[count++] = {point, p.width*.5f, (point-TheCamera.GetPosition()).MagnitudeSqr(),
                color.r, color.g, color.b, Channel(p.opacity*255)};
        }
    }
    std::sort(sprites.begin(), sprites.begin()+count, [](const auto& a, const auto& b){ return a.depth > b.depth; });
    auto draw = [&beam](const CloudSprite& s) {
        RwV3d screen;
        float w, h;
        if (!s.a || !CSprite::CalcScreenCoors(s.point, &screen, &w, &h, true) || screen.z < beam.nearClip) return;
        CSprite::RenderBufferedOneXLUSprite(screen.x, screen.y, screen.z, s.radius*w, s.radius*h,
            s.r, s.g, s.b, 255, 1.f/screen.z, s.a);
    };
    CSprite::FlushSpriteBuffer();
    void* previous = nullptr;
    RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &previous);
    const auto depth = rw::GetRenderState(rw::ZTESTENABLE);
    const auto alpha = rw::GetRenderState(rw::ALPHATESTFUNC);
    rw::SetRenderState(rw::ZTESTENABLE, TRUE);
    rw::SetRenderState(rw::ALPHATESTFUNC, rw::ALPHAALWAYS);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, RwTextureGetRaster(gpCollisionSmokeTex));
    for (int i=0; i<count; ++i) draw(sprites[i]);
    CSprite::FlushSpriteBuffer();
    if (gpPointlightTex) {
        // Depth-tested samples of the same pointlight used for III's fog.
        // Spread follows distance along each ray instead of camera distance.
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, RwTextureGetRaster(gpPointlightTex));
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDONE);
        for (int i = 0; i < 4; ++i) {
            const auto& l = Site().lenses[i];
            const auto aim = Sweep(i, sweepTime, pulse);
            const CVector a(l.x, l.y, l.z), ray = CVector(aim.x, aim.y, beam.target) - a;
            const auto color=Site().beamColors[l.red];
            const float spread = beam.spread*ray.Magnitude();
            for (int j = 0; j < beam.samples; ++j) {
                const float f = (j+.5f)/beam.samples;
                const float k = (1.f-beam.attenuation*f)*aim.power;
                draw({Site().origin + a + ray*f, beam.radius + spread*f, 0,
                    Channel(color.r*k), Channel(color.g*k), Channel(color.b*k), 255});
            }
        }
        CSprite::FlushSpriteBuffer();
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
    }
    rw::SetRenderState(rw::ALPHATESTFUNC, alpha);
    rw::SetRenderState(rw::ZTESTENABLE, depth);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, previous);
}
}
