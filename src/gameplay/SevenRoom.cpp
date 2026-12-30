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
#ifdef EX_PHOTO_MODE
#include "PhotoMode.h"
#endif
#include <algorithm>
#include <array>
#include <cstring>

// Owned by CParticle. Read the current texture after any live TXD reload.
extern RwTexture *gpCollisionSmokeTex, *gpPointlightTex;

namespace SevenRoom {
namespace {
const CVector origin(895.2f, -416.75f, 14.f);
bool active = false;
bool render = false;
uint32 lastAttempt = 0;
float time = 0;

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
std::array<Actor, std::size(cast)> actors;

void ReleaseRequest(size_t index)
{
    auto& owner = actors[index];
    if (!owner.requested) return;
    owner.requested = false;
    // Peds, unlike buildings, do not enter the streamer's discard list when
    // loaded. Only release requests we started, and never undo a later claim.
    const int id = cast[index].model;
    auto* info = CModelInfo::GetModelInfo(id);
    if (info && info->GetModelType() == MITYPE_PED &&
        !_stricmp(info->GetModelName(), cast[index].name) &&
        CStreaming::ms_aInfoForModel[id].m_flags == 0)
        CStreaming::SetModelIsDeletable(id);
}

void Clear()
{
    // Replay temporarily replaces the entire ped pool with its own snapshot.
    // During shutdown the restored original pool is torn down by the engine.
    if (active && !CReplay::IsPlayingBack()) {
        for (size_t i = 0; i < actors.size(); ++i) {
            ReleaseRequest(i);
            if (auto* p = actors[i].Owned(cast[i].model)) {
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
    return CollectionFeatures::Enabled("GTA_COLLECTION_CLASSIC") &&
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
    const auto at = origin + CVector(x, y, z);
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
    const auto offset = FindPlayerPed()->GetPosition() - origin;
    const float range = active ? 21.f : 16.f;
    if (std::abs(offset.z - 1.5f) > 3.f ||
        offset.x*offset.x + (offset.y-3)*(offset.y-3) > range*range) return nullptr;
    auto* room = Surface(.14f, 8.19f, .55f);
    if (!room || (room->GetPosition() - origin).MagnitudeSqr() > .0025f) return nullptr;
    const int id = room->GetModelIndex();
    if (id < 0 || id >= MODELINFOSIZE || !CStreaming::HasModelLoaded(id)) return nullptr;
    auto* info = CModelInfo::GetModelInfo(id);
    if (!info || !info->IsSimple() || !info->GetRwObject() ||
        _stricmp(info->GetModelName(), "sevenroom")) return nullptr;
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
        const Placement& s = cast[i];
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
        const CVector at = origin + CVector(s.x, s.y, s.z + FEET_OFFSET);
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
    if (CTimer::GetIsPaused() || CReplay::IsPlayingBack() || FrontEndMenuManager.m_bMenuActive)
        return;
#ifdef EX_PHOTO_MODE
    if (CPhotoMode::IsPhotoModeEnabled()) return;
#endif
    auto* room = Playing() ? Room() : nullptr;
    if (!room) {
        if (active) Clear();
        return;
    }
    const uint32 now = CTimer::GetTimeInMilliseconds();
    time = (now % 12000) * .001f;
    if (active && now - lastAttempt < 150) return;
    active = true;
    lastAttempt = now;
    Populate(room);
    // Alternate short native gestures. Keep the bartender's hands clear of
    // the taps and leave AI reactions, physics and idle stances intact.
    for (size_t i = 0; i < actors.size(); ++i) {
        if (!cast[i].chat || std::fmod(time/6 + cast[i].phase, 1.f) > .08f) continue;
        auto* p = actors[i].Owned(cast[i].model);
        if (!p || p->GetPedState() != PED_IDLE || !p->m_rwObject ||
            RpAnimBlendClumpGetAssociation(p->GetClump(), ANIM_STD_CHAT)) continue;
        if (auto* chat = CAnimManager::BlendAnimation(p->GetClump(), ASSOCGRP_STD, ANIM_STD_CHAT, 4.f)) {
            chat->flags &= ~ASSOC_REPEAT;
            chat->flags |= ASSOC_FADEOUTWHENDONE | ASSOC_DELETEFADEDOUT;
        }
    }
}

void Light(int i)
{
    const auto& lamp = lenses[i];
    const auto aim = Sweep(i, time);
    const CVector source = origin + CVector(lamp.x, lamp.y, lamp.z);
    const CVector target = origin + CVector(aim.x, aim.y, .49f);
    const uint8 r = lamp.red ? 255 : 61, g = lamp.red ? 42 : 143, b = lamp.red ? 29 : 255;
    const float gain = aim.power/255.f;
    CCoronas::RegisterCorona(0xC7500000u + i, r, g, b, uint8(193*aim.power), source, .17f,
        24.f, CCoronas::TYPE_NORMAL, CCoronas::FLARE_NONE, CCoronas::REFLECTION_OFF,
        CCoronas::LOSCHECK_ON, CCoronas::STREAK_OFF, 0.f);
    CPointLights::AddLight(CPointLights::LIGHT_POINT, target + CVector(0,0,.66f), CVector(0,0,0),
        1.75f, r*gain, g*gain, b*gain, CPointLights::FOG_NONE, false);
    // Project the native soft light onto the podium and the adjacent floor.
    // These are dynamic shadow entries and must be submitted per draw.
    if (gpShadowExplosionTex) {
        CVector above = target + CVector(0,0,.23f);
        const float k = .50f*aim.power;
        CShadows::StoreShadowToBeRendered(SHADOWTYPE_ADDITIVE, gpShadowExplosionTex, &above,
            0, .94f, .82f, 0, 255, uint8(r*k), uint8(g*k), uint8(b*k), .86f, false, 1);
    }
}
}

void OnEvent(std::uint32_t event)
{
    if (event == RE3_MOD_PROCESS) Tick();
    if (event == RE3_MOD_GAME_SHUTDOWN && active) Clear();
    if (event != RE3_MOD_RENDER_WORLD) return;
    render = active && Classic() && Playing() && Room();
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
    std::array<CloudSprite, 40> sprites;
    int count = 0;
    for (int side = 0; side < 2; ++side) {
        for (int j = 0; j < 20; ++j) {
            const auto p = Cloud(side, j, time);
            const CVector point = origin + CVector(p.x, p.y, p.z);
            sprites[count++] = {point, p.width*.5f, (point-TheCamera.GetPosition()).MagnitudeSqr(),
                uint8(side ? 153 : 117), 117, uint8(side ? 130 : 173), uint8(p.opacity*255)};
        }
    }
    std::sort(sprites.begin(), sprites.end(), [](const auto& a, const auto& b){ return a.depth > b.depth; });
    auto draw = [](const CloudSprite& s) {
        RwV3d screen;
        float w, h;
        if (!s.a || !CSprite::CalcScreenCoors(s.point, &screen, &w, &h, true) || screen.z < .3f) return;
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
    for (const auto& s : sprites) draw(s);
    CSprite::FlushSpriteBuffer();
    if (gpPointlightTex) {
        // Depth-tested samples of the same pointlight used for III's fog.
        // Spread follows distance along each ray instead of camera distance.
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, RwTextureGetRaster(gpPointlightTex));
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDONE);
        for (int i = 0; i < 4; ++i) {
            const auto& l = lenses[i];
            const auto aim = Sweep(i, time);
            const CVector a(l.x, l.y, l.z), ray = CVector(aim.x, aim.y, .49f) - a;
            const float spread = .18f*ray.Magnitude();
            for (int j = 0; j < 24; ++j) {
                const float f = (j+.5f)/24;
                const float k = (1.f-.58f*f)*aim.power;
                draw({origin + a + ray*f, .13f + spread*f, 0,
                    uint8((l.red ? 15 : 4)*k), uint8((l.red ? 3 : 8)*k), uint8((l.red ? 2 : 15)*k), 255});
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
