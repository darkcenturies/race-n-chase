#include "common.h"
#include "CollectionFeatures.h"
#include "AlphaWeaponHost.h"
#include "MinigunGripScope.h"
#include "MinigunRotor.h"
#include "MineGrip.h"
#include "CutsceneMgr.h"
#include "Bones.h"
#include "ExtendedGripMath.h"
#include "RpAnimBlend.h"
#include "AnimManager.h"
#include "AnimBlendAssociation.h"
#include "VehiclePoseLayers.h"
#include "GripHost.h"
#include "Quaternion.h"
#include "RwHelper.h"
#include "Explosion.h"
#include "ModelInfo.h"
#include "Replay.h"
#include "Object.h"
#include "Vehicle.h"
#include "Particle.h"
#include "PointLights.h"
#include "Pickups.h"
#include "PlayerPed.h"
#include "Pools.h"
#include "Streaming.h"
#include "Timer.h"
#include "Upstate.h"
#include "Weapon.h"
#include "WeaponInfo.h"
#include "World.h"
#include <array>
#include <string>
#include <map>

int CollectionFeatures::ArsenalSlot(int weapon) {
    const auto& settings = WeaponBindings::Get();
    if (weapon != settings.from || settings.to<0 || !ExtendedArsenal()) return weapon;
    const int model=CWeaponInfo::GetWeaponInfo(eWeaponType(settings.to))->m_nModelId;
    return WeaponBindings::Matches(model,settings.to) && CModelInfo::GetModelInfo(model) ? settings.to : weapon;
}

namespace {
struct MinigunSpin { gta2k_minigun::Spin motion; uint32 last=0; };
std::map<CPed*,MinigunSpin> minigunSpins;
struct WeaponSite {
    eWeaponType weapon;
    CVector position;
    unsigned ammo;
    int pickup = -1;
};
std::vector<WeaponSite>& Sites() {
    static auto sites=[] {
        std::vector<WeaponSite> result;
        for (const auto& site:WeaponBindings::Get().sites)
            result.push_back({eWeaponType(site.id),CVector(site.x,site.y,site.z),
                              unsigned(WeaponBindings::Lookup(site.id)->ammo)});
        return result;
    }();
    return sites;
}
struct Charge {
    int object = -1;
    int vehicle = -1;
    int prop = -1;
    bool stuck = false;
    CVector velocity{};
    CMatrix attachment;
    uint32 detonateAt = 0;
    uint32 nextSparkAt = 0;
};
const WeaponBindings::ChargeSettings& Tuning() { return WeaponBindings::Get().charge; }
std::array<Charge, 8> charges{};

CVector FusePoint(float remaining) {
    return CVector(Tuning().bend * remaining * remaining, 0.f, Tuning().height + Tuning().length * remaining);
}

float FuseRemaining(const Charge& charge, uint32 now) {
    return Clamp(float(int32(charge.detonateAt - now)) / Tuning().fuse, 0.f, 1.f);
}

void EmitFuseSparks(CObject& bomb, float remaining, uint32 now) {
    const auto& matrix = bomb.GetMatrix();
    const auto tip = matrix * FusePoint(remaining);
    const float angle = float((now / Tuning().interval) % 16) * (TWOPI / 16.f);
    const auto outward = matrix.GetRight() * Cos(angle) + matrix.GetForward() * Sin(angle);
    for (const auto& spark:WeaponBindings::Get().sparks)
        CParticle::AddParticle(PARTICLE_SPARK_SMALL, tip,
            outward*spark.side + matrix.GetUp()*spark.lift, nullptr, spark.size,
            RwRGBA{spark.red,spark.green,spark.blue,255}, 0, 0, 0, spark.lifetime);
}

uint32 nextScan = 0;
bool Available(int model) {
    if (WeaponBindings::Inventory(model) < 0) return false;
    const auto* info = CModelInfo::GetModelInfo(model);
    return info && CModelInfo::GetColModel(model);
}
bool Load(int model) {
    if (!Available(model)) return false;
    CStreaming::RequestModel(model, 0);
    CStreaming::LoadAllRequestedModels(false);
    return CStreaming::HasModelLoaded(model);
}
CObject* Object(const Charge& charge) {
    return charge.object < 0 ? nullptr : CPools::GetObject(charge.object);
}
void Remove(Charge& charge) {
    if (auto* object = Object(charge)) {
        CWorld::Remove(object);
        delete object;
    }
    charge = {};
}
bool FreeObject() {
    auto* pool = CPools::GetObjectPool();
    if (!pool) return false;
    for (int i = 0; i < pool->GetSize(); ++i)
        if (!pool->GetSlot(i)) return true;
    return false;
}
void MoveCharge(CObject& object, const CMatrix& matrix) {
    CWorld::Remove(&object);
    object.GetMatrix() = matrix;
    object.GetMatrix().UpdateRW();
    object.UpdateRwFrame();
    CWorld::Add(&object);
}

void StickCharge(Charge& charge, CMatrix& matrix, const CColPoint& hit, CEntity& surface) {
    auto normal = hit.normal;
    normal.Normalise();
    if (DotProduct(normal, charge.velocity) > 0.f)
        normal = -normal;
    const CVector axis = Abs(normal.z) > .95f ? CVector(0.f, 1.f, 0.f) : CVector(0.f, 0.f, 1.f);
    auto right = CrossProduct(axis, normal);
    right.Normalise();
    matrix.GetRight() = right;
    matrix.GetForward() = CrossProduct(normal, right);
    matrix.GetUp() = normal;
    matrix.SetTranslateOnly(hit.point + normal * Tuning().contact);

    charge.stuck = true;
    if (surface.IsVehicle())
        charge.vehicle = CPools::GetVehicleRef(static_cast<CVehicle*>(&surface));
    else if (surface.IsObject())
        charge.prop = CPools::GetObjectRef(static_cast<CObject*>(&surface));
    if (charge.vehicle >= 0 || charge.prop >= 0)
        charge.attachment = Invert(surface.GetMatrix()) * matrix;
}

void UpdateCharge(Charge& charge, CObject& object) {
    if (charge.stuck) {
        CEntity* target = nullptr;
        if (charge.vehicle >= 0)
            target = CPools::GetVehicle(charge.vehicle);
        else if (charge.prop >= 0)
            target = CPools::GetObject(charge.prop);
        if (target)
            MoveCharge(object, target->GetMatrix() * charge.attachment);
        return;
    }

    const float step = CTimer::GetTimeStep();
    if (step <= 0.f) return;
    CMatrix next = object.GetMatrix();
    const auto start = next.GetPosition();
    const auto end = start + charge.velocity * step - CVector(0.f, 0.f, .5f * GRAVITY * step * step);

    CColPoint hit{};
    CEntity* surface = nullptr;
    if (CWorld::ProcessLineOfSight(start, end, hit, surface,
                                   true, true, false, true, true, false) && surface) {
        StickCharge(charge, next, hit, *surface);
    } else {
        charge.velocity.z -= GRAVITY * step;
        next.RotateX(Tuning().spin * step);
        next.SetTranslateOnly(end);
    }
    MoveCharge(object, next);
}
}

namespace {
extended::GripVector GripVector(const RwV3d& v) { return {v.x, v.y, v.z}; }
RwV3d GripPoint(const extended::GripVector& v) { return {v[0], v[1], v[2]}; }

RwMatrix TurnArm(const RwMatrix& original, const extended::GripVector& from,
                 const extended::GripVector& to, const extended::GripVector& position) {
    const auto q = extended::GripTurn(from, to);
    RwMatrix rotation, result;
    RwMatrixSetIdentity(&rotation);
    CQuaternion(q[0], q[1], q[2], q[3]).Get(&rotation);
    RwMatrixUpdate(&rotation);
    rw::Matrix::mult(&result, &original, &rotation);
    result.pos = GripPoint(position);
    RwMatrixUpdate(&result);
    return result;
}

bool FitArm(const RwMatrix* old, RwMatrix* posed, const RwV3d& goal) {
    using extended::Sub;
    const auto shoulder = GripVector(old[0].pos);
    const auto elbow = GripVector(old[1].pos);
    const auto wrist = GripVector(old[2].pos);
    extended::GripVector bent, reached;
    if (!extended::GripElbow(shoulder, elbow, wrist, GripVector(goal), bent, reached))
        return false;
    posed[0] = TurnArm(old[0], Sub(elbow, shoulder), Sub(bent, shoulder), shoulder);
    posed[1] = TurnArm(old[1], Sub(wrist, elbow), Sub(reached, bent), bent);
    RwMatrix inverse, wristLocal;
    RwMatrixInvert(&inverse, &old[1]);
    rw::Matrix::mult(&wristLocal, &old[2], &inverse);
    rw::Matrix::mult(&posed[2], &wristLocal, &posed[1]);
    posed[2].pos = GripPoint(reached);
    RwMatrixUpdate(&posed[2]);
    return true;
}
}

AnimationId Re3ViceCityGunReload(AnimationId fire) {
    return fire == ANIM_STD_PYTHON_FIRE ? ANIM_STD_PYTHON_RELOAD : ANIM_STD_NUM;
}

AnimationId Re3ViceCityGunCrouch(AnimationId alternate) {
    return alternate == ANIM_STD_PYTHON_CFIRE ? alternate : ANIM_STD_RBLOCK_SHOOT;
}

void Re3ViceCityCrouchLoop(float& start, float& end) {
    const auto& data=WeaponBindings::Get();
    if (data.crouchEnd>data.crouchStart) {
        start = data.crouchStart / 30.f;
        end = data.crouchEnd / 30.f;
    }
}

void Re3AlphaWeaponRemoved(CPed& ped) { minigunSpins.erase(&ped); }

void Re3UpdateHeldWeaponPose(CPed& ped) {
    if (!WeaponBindings::Matches(ped.m_wepModelID,WEAPONTYPE_MINIGUN) || !ped.m_pWeaponModel) return;
    auto& state = minigunSpins[&ped];
    const uint32 now = CTimer::GetTimeInMilliseconds();
    if (state.last == now) return;
    const float dt = state.last ? float(now-state.last)*.001f : 0.f;
    state.last = now;
    state.motion.Step(dt, ped.bIsAttacking && ped.m_nPedState == PED_ATTACK &&
        ped.GetWeapon()->m_nAmmoInClip > 0);
}

void Re3VisitAlphaWeapon(CPed& ped, void (*visit)(RpAtomic*, void*), void* user) {
    auto* atomic = ped.m_pWeaponModel;
    if (!atomic) return;
    auto* geometry = RpAtomicGetGeometry(atomic);
    using namespace gta2k_minigun;
    const auto& spec=WeaponBindings::Get().rotor;
    if (!WeaponBindings::Matches(ped.m_wepModelID,WEAPONTYPE_MINIGUN) || !geometry ||
        !spec.count || RpGeometryGetNumVertices(geometry) != spec.body + spec.count ||
        geometry->numMorphTargets != 1) {
        visit(atomic, user);
        return;
    }
    auto* target = RpGeometryGetMorphTarget(geometry,0);
    auto* vertices = RpMorphTargetGetVertices(target);
    auto* normals = RpMorphTargetGetVertexNormals(target);
    if (!vertices || !normals) { visit(atomic, user); return; }
    const auto spin = minigunSpins.find(&ped);
    const float angle = spin == minigunSpins.end() ? 0.f : spin->second.motion.angle;
    // Instances share geometry. Restore CPU vertices and mark the GPU buffer
    // dirty after this draw, so other peds and pickups retain their own pose.
    struct RotorScope {
        RpGeometry* geometry;
        RwV3d *vertices, *normals;
        // A per-call inline buffer keeps ordinary draws allocation-free.
        // Larger custom meshes use scratch storage with the same lifetime.
        std::array<RwV3d,512> local;
        std::vector<RwV3d> extra;
        RwV3d* saved;
        int count;
        RotorScope(RpGeometry* g,RwV3d* v,RwV3d* n,float angle,const WeaponBindings::Rotor& spec)
            :geometry(g),vertices(v+spec.body),normals(n+spec.body),count(spec.count) {
            if (size_t(2*count)>local.size()) extra.resize(2*count);
            saved=extra.empty() ? local.data() : extra.data();
            std::copy_n(vertices,count,saved);
            std::copy_n(normals,count,saved+count);
            RpGeometryLock(geometry,rpGEOMETRYLOCKVERTICES|rpGEOMETRYLOCKNORMALS);
            for(int i=0;i<spec.count;++i) {
                const auto p=Rotate({vertices[i].x,vertices[i].y,vertices[i].z},angle,true,spec);
                const auto n=Rotate({normals[i].x,normals[i].y,normals[i].z},angle,false,spec);
                vertices[i]={p[0],p[1],p[2]};normals[i]={n[0],n[1],n[2]};
            }
            RpGeometryUnlock(geometry);
        }
        ~RotorScope() {
            RpGeometryLock(geometry,rpGEOMETRYLOCKVERTICES|rpGEOMETRYLOCKNORMALS);
            std::copy_n(saved,count,vertices);
            std::copy_n(saved+count,count,normals);
            RpGeometryUnlock(geometry);
        }
    } rotor(geometry,vertices,normals,angle,spec);
    visit(atomic, user);
}

void Re3RenderAlphaWeapon(CPed& ped) {
    Re3VisitAlphaWeapon(ped, [](RpAtomic* atomic, void*) { RpAtomicRender(atomic); }, nullptr);
}

void Re3ClearAlphaWeaponPoses(CPed& ped, bool switching) {
    auto* clump = ped.GetClump();
    if (!clump) return;
    const auto weapon = ped.GetWeapon()->m_eWeaponType;
    const bool interrupted = switching || ped.bInVehicle || !ped.IsPedInControl() ||
        ped.bIsInTheAir || ped.bIsLanding;
    for (auto* assoc = RpAnimBlendClumpGetFirstAssociation(clump); assoc;
         assoc = RpAnimBlendGetNextAssociation(assoc)) {
        const int id = assoc->animId;
        if (id < ANIM_STD_PYTHON_FIRE || id > ANIM_STD_MINE_UNDER) continue;
        const bool matches = id <= ANIM_STD_PYTHON_RELOAD ? weapon == WEAPONTYPE_MAGNUM :
            id == ANIM_STD_MINIGUN_FIRE ? weapon == WEAPONTYPE_MINIGUN : weapon == WEAPONTYPE_TIMEBOMB;
        if (!interrupted && matches) continue;
        // A paused aim/reload must not hold the torso after stowing a weapon.
        // Cancel its callback too: deleting a windup must not start a throw.
        assoc->callbackType = CAnimBlendAssociation::CB_NONE;
        assoc->callback = nullptr;
        assoc->callbackArg = nullptr;
        assoc->flags &= ~ASSOC_RUNNING;
        assoc->flags |= ASSOC_DELETEFADEDOUT;
        assoc->blendAmount = 0.f;
        assoc->blendDelta = -1000.f;
    }
}

void Re3UpdateMineCarry(CPlayerPed& ped) {
    auto* clump = ped.GetClump();
    if (!clump || !Gta2kHasWeaponPoseAnimations()) return;
    auto* carry = RpAnimBlendClumpGetAssociation(clump, ANIM_STD_MINE_HOLD);
    const bool holding = ped.GetWeapon()->m_eWeaponType == WEAPONTYPE_TIMEBOMB &&
        WeaponBindings::Matches(ped.m_wepModelID,WEAPONTYPE_TIMEBOMB) && !ped.bInVehicle && ped.bIsStanding &&
        !ped.bIsDucking && !ped.bIsInTheAir && !ped.bIsLanding && ped.IsPedInControl() &&
        (ped.m_nPedState == PED_IDLE || ped.m_nPedState == PED_NONE || ped.m_nPedState == PED_SEEK_POS ||
         ped.m_nPedState == PED_SEEK_ENTITY) && ped.m_nMoveState != PEDMOVE_SPRINT;
    if (holding) {
        if (!carry) {
            carry = CAnimManager::AddAnimation(clump, ASSOCGRP_STD, ANIM_STD_MINE_HOLD);
            carry->blendAmount = 0.f;
            carry->blendDelta = 6.f;
        } else if (carry->blendDelta < 0.f) {
            carry->blendDelta = 6.f;
        }
    } else if (carry && carry->blendDelta >= 0.f) {
        carry->blendDelta = -8.f;
        carry->flags |= ASSOC_DELETEFADEDOUT;
    }
}

Re3MinigunGripScope::Re3MinigunGripScope(CPed& ped) {
    if (!WeaponBindings::Matches(ped.m_wepModelID,WEAPONTYPE_MINIGUN) || ped.bInVehicle || ped.bIsInTheAir || ped.bIsLanding ||
        !ped.IsPedInControl() || !ped.GetClump())
        return;

    auto* clump = ped.GetClump();
    const auto& g=WeaponBindings::Get().carry;
    if (!g.turn) return;
    const auto* fire = RpAnimBlendClumpGetAssociation(clump, ANIM_STD_MINIGUN_FIRE);
    if (Gta2kHasWeaponPoseAnimations() && fire && fire->blendAmount > g.blend)
        return;
    hierarchy = IsClumpSkinned(clump) ? GetAnimHierarchyFromSkinClump(clump) : nullptr;
    if (IsClumpSkinned(clump) && !hierarchy)
        return;
    constexpr int tags[] = {BONE_upperarmr, BONE_lowerarmr, BONE_Rhand,
                            BONE_upperarml, BONE_lowerarml, BONE_Lhand};
    RwMatrix old[6], posed[6];
    int indices[6]{};
    for (int i = 0; i < 6; ++i) {
        if (hierarchy) {
            indices[i] = RpHAnimIDGetIndex(hierarchy, tags[i]);
            if (indices[i] < 0 || indices[i] >= hierarchy->numNodes)
                return;
            bones[i].skin = &hierarchy->matrices[indices[i]];
            old[i] = *bones[i].skin;
        } else {
            auto* node = RpAnimBlendClumpFindFrame(clump, ConvertBoneTag2BoneName(tags[i]));
            if (!node || !node->frame || !RwFrameGetParent(node->frame))
                return;
            bones[i].frame = node->frame;
            bones[i].saved = *RwFrameGetMatrix(node->frame);
            old[i] = *RwFrameGetLTM(node->frame);
        }
        posed[i] = old[i];
    }

    // The relaxed locomotion wrist points the gun at the ground. Carry it
    // across the hips until the firing animation has raised the barrel.
    const auto forward = ped.GetForward();
    const auto right = ped.GetRight();
    const auto up = ped.GetUp();
    const float facing = DotProduct(old[2].right, forward);
    const RwV3d handle{g.x,g.y,g.z};
    RwV3d support;
    RwV3dTransformPoints(&support, &handle, 1, &old[2]);
    const float reach = (CVector(old[4].pos) - old[3].pos).Magnitude() +
                        (CVector(old[5].pos) - old[4].pos).Magnitude();
    const float excess = (CVector(support) - old[3].pos).Magnitude() - reach;
    const float carry = Max(Clamp((g.facing - facing) / g.turn, 0.f, 1.f),
                            Clamp((excess + g.reach) / g.extension, 0.f, 1.f));
    if (carry > 0.f) {
        const CVector hip = CVector(old[0].pos) + right * g.side + forward * g.forward + up * g.height;
        const auto wrist = old[2].pos * (1.f - carry) + hip * carry;
        if (!FitArm(old, posed, wrist))
            return;
        CVector axis = old[2].right * (1.f - carry) + (forward - right * g.angle) * carry;
        axis.Normalise();
        CVector side = CrossProduct(up, axis);
        side.Normalise();
        posed[2].right = axis;
        posed[2].up = side;
        posed[2].at = CrossProduct(axis, side);
        RwMatrixUpdate(&posed[2]);
    }
    RwV3dTransformPoints(&support, &handle, 1, &posed[2]);
    if (!FitArm(old + 3, posed + 3, support))
        return;

    if (hierarchy) {
        const int count = hierarchy->numNodes;
        std::vector<int> parents(count, -1), stack(1, -1);
        int parent = -1;
        for (int i = 0; i < count; ++i) {
            parents[i] = parent;
            const auto flags = hierarchy->nodeInfo[i].flags;
            if (flags & rpHANIMPUSHPARENTMATRIX) stack.push_back(parent);
            if (flags & rpHANIMPOPPARENTMATRIX) {
                if (stack.empty()) return;
                parent = stack.back();
                stack.pop_back();
            } else {
                parent = i;
            }
        }
        savedSkin.assign(hierarchy->matrices, hierarchy->matrices + count);
        for (int i = 0; i < count; ++i) {
            int arm = -1;
            for (int ancestor = i; ancestor >= 0 && arm < 0; ancestor = parents[ancestor])
                for (int j = 0; j < 6; ++j)
                    if (ancestor == indices[j]) { arm = j; break; }
            if (arm < 0) continue;
            RwMatrix inverse, child;
            RwMatrixInvert(&inverse, &old[arm]);
            rw::Matrix::mult(&child, &savedSkin[i], &inverse);
            rw::Matrix::mult(&hierarchy->matrices[i], &child, &posed[arm]);
        }
    } else {
        for (int i = 0; i < 6; ++i) {
            auto* frame = bones[i].frame;
            RwMatrix inverse;
            RwMatrixInvert(&inverse, RwFrameGetLTM(RwFrameGetParent(frame)));
            rw::Matrix::mult(RwFrameGetMatrix(frame), &posed[i], &inverse);
            RwMatrixUpdate(RwFrameGetMatrix(frame));
            RwFrameUpdateObjects(frame);
        }
    }
    active = true;
}

Re3MinigunGripScope::~Re3MinigunGripScope() {
    if (!active) return;
    if (hierarchy) {
        std::copy(savedSkin.begin(), savedSkin.end(), hierarchy->matrices);
    } else {
        for (const auto& bone : bones) {
            *RwFrameGetMatrix(bone.frame) = bone.saved;
            RwFrameUpdateObjects(bone.frame);
        }
    }
}

bool Re3AlphaWeaponHandOffset(int model, CMatrix& offset) {
    return Re3WeaponGrip(model,offset);
}

static bool HeldWeaponTransform(CPed& ped, int model, CMatrix& result) {
    auto* clump = ped.GetClump();
    // Use the same right-hand transform as the renderer for both rig types.
    const auto* hand = ped.m_pFrames[PED_HANDR];
    if (!clump || !hand) return false;
    const RwMatrix* handMatrix = nullptr;
    if (IsClumpSkinned(clump)) {
        auto* hierarchy = GetAnimHierarchyFromSkinClump(clump);
        if (!hierarchy) return false;
        const int index = RpHAnimIDGetIndex(hierarchy, hand->nodeID);
        if (index >= 0 && index < hierarchy->numNodes) handMatrix = &hierarchy->matrices[index];
    } else if (hand->frame) {
        handMatrix = RwFrameGetLTM(hand->frame);
    }
    if (!handMatrix) return false;
    RwMatrix matrix;
    Re3CharacterWeaponAttachment(clump, model, handMatrix, &matrix);
    result.GetRight() = matrix.right;
    result.GetForward() = matrix.up;
    result.GetUp() = matrix.at;
    result.SetTranslateOnly(matrix.pos);
    return true;
}

void Re3MinigunShot(CWeapon& weapon, CEntity& shooter, const CVector& source) {
    const auto& settings=WeaponBindings::Get();
    const auto& fx=settings.muzzle;
    if (!fx.range) return;
    CVector muzzle = source, axis = shooter.GetForward();
    if (shooter.IsPed()) {
        auto& ped = static_cast<CPed&>(shooter);
        Re3MinigunGripScope grip(ped);
        CMatrix held;
        if (settings.rotor.count && WeaponBindings::Matches(ped.m_wepModelID,WEAPONTYPE_MINIGUN) && HeldWeaponTransform(ped, ped.m_wepModelID, held)) {
            const auto& a = settings.rotor.axis;
            axis = Multiply3x3(held, CVector(a[0], a[1], a[2]));
            axis.Normalise();
            muzzle = held * weapon.GetInfo()->m_vecFireOffset;
        }
    }

    CVector right(axis.y, -axis.x, 0.f);
    if (right.MagnitudeSqr() < .0001f) right = shooter.GetRight();
    right.Normalise2D();
    const CVector port = muzzle - axis * fx.rear + right * fx.side;
    weapon.AddGunshell(&shooter, port, CVector2D(right.x, right.y), fx.shell);

    const CVector still(0.f, 0.f, 0.f);
    CPointLights::AddLight(CPointLights::LIGHT_POINT, muzzle, still, fx.range,
                           fx.red, fx.green, fx.blue, CPointLights::FOG_NONE, false);
    CParticle::AddParticle(PARTICLE_GUNFLASH_NOANIM, muzzle, still, nil, fx.first);
    CParticle::AddParticle(PARTICLE_GUNFLASH_NOANIM, muzzle + axis * fx.middleOffset, still, nil, fx.middle);
    CParticle::AddParticle(PARTICLE_GUNFLASH_NOANIM, muzzle + axis * fx.endOffset, still, nil, fx.end);
    CParticle::AddParticle(PARTICLE_GUNSMOKE2, muzzle, axis * fx.smoke);
}

bool Re3ThrowTimeBomb(CEntity* owner, const CVector& source, float power) {
    auto* player = FindPlayerPed();
    if (!player || owner != player || player->bInVehicle || player->DyingOrDead() ||
        CCutsceneMgr::IsCutsceneProcessing() || CReplay::IsPlayingBack()) return false;
    auto slot = charges.begin();
    for (; slot != charges.end() && Object(*slot); ++slot) {}
    const int model = CWeaponInfo::GetWeaponInfo(WEAPONTYPE_TIMEBOMB)->m_nModelId;
    if (!Tuning().fuse || slot == charges.end() || !FreeObject() || !Load(model)) return false;

    auto* object = new CObject(model, true);
    if (!object) return false;
    object->ObjectCreatedBy = TEMP_OBJECT;
    const auto now = CTimer::GetTimeInMilliseconds();
    object->m_nEndOfLifeTime = now + 600000;
    ++CObject::nNoTempObjects;
    object->bUsesCollision = false;
    object->bAffectedByGravity = false;
    object->bExplosionProof = true;
    object->SetIsStatic(true);
    const float throwStrength = Tuning().power * power + Tuning().speed;
    *slot = {};
    slot->object = CPools::GetObjectRef(object);
    slot->velocity = player->GetForward() * throwStrength + player->GetMoveSpeed();
    slot->velocity.z += (Tuning().lift * power + Tuning().rise) * throwStrength;
    slot->detonateAt = now + Tuning().fuse;
    slot->nextSparkAt = now;

    auto& release = object->GetMatrix();
    release.SetTranslate(source);
    HeldWeaponTransform(*player, model, release);
    CColPoint hit{};
    CEntity* surface = nullptr;
    const auto position = release.GetPosition();
    const auto center = CVector(player->GetPosition().x, player->GetPosition().y, position.z);
    if (CWorld::ProcessLineOfSight(center, position, hit, surface,
                                   true, true, false, true, true, false) && surface)
        StickCharge(*slot, release, hit, *surface);
    object->GetMatrix().UpdateRW();
    object->UpdateRwFrame();
    CWorld::Add(object);
    return true;
}

bool Re3TimeBombFusePoints(CObject& object, CVector (&points)[2][12]) {
    if (object.GetModelIndex() != CWeaponInfo::GetWeaponInfo(WEAPONTYPE_TIMEBOMB)->m_nModelId)
        return false;
    const auto now = CTimer::GetTimeInMilliseconds();
    float remaining = 0.f;
    for (const auto& charge : charges) {
        if (Object(charge) == &object) {
            remaining = FuseRemaining(charge, now);
            break;
        }
    }
    if (remaining <= 0.f) return false;

    // Two crossed strips give the short cord some thickness from any view.
    constexpr int segments = 5;
    const float halfWidth = WeaponBindings::Get().cord.width;
    if (!halfWidth) return false;
    for (int strip = 0; strip < 2; ++strip) {
        const auto span = strip ? CVector(0.f, halfWidth, 0.f) : CVector(halfWidth, 0.f, 0.f);
        for (int i = 0; i <= segments; ++i) {
            const auto mid = FusePoint(remaining * i / segments);
            for (int side = 0; side < 2; ++side) {
                points[strip][2 * i + side] = mid + span * (side ? 1.f : -1.f);
            }
        }
    }
    return true;
}

void Re3RenderTimeBombFuse(CObject& object) {
    CVector points[2][12];
    if (!Re3TimeBombFusePoints(object, points)) return;
    constexpr int segments = 5;
    const auto& colour=WeaponBindings::Get().cord;
    RwIm3DVertex vertices[2][12]{};
    for (int strip = 0; strip < 2; ++strip) {
        for (int i = 0; i < 12; ++i) {
            const auto p = object.GetMatrix() * points[strip][i];
            auto& vertex = vertices[strip][i];
            RwIm3DVertexSetPos(&vertex, p.x, p.y, p.z);
            if (i >= 10) RwIm3DVertexSetRGBA(&vertex, colour.tipRed, colour.tipGreen, colour.tipBlue, 255);
            else RwIm3DVertexSetRGBA(&vertex, colour.red, colour.green, colour.blue, 255);
        }
    }
    void* raster = nullptr;
    RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &raster);
    const auto cull = rw::GetRenderState(rw::CULLMODE);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
    rw::SetRenderState(rw::CULLMODE, rwCULLMODECULLNONE);
    for (auto& strip : vertices) {
        if (RwIm3DTransform(strip, 2 * (segments + 1), nullptr, rwIM3D_ALLOPAQUE)) {
            rw::im3d::RenderPrimitive(rw::PRIMTYPETRISTRIP);
            RwIm3DEnd();
        }
    }
    rw::SetRenderState(rw::CULLMODE, cull);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, raster);
}

void Re3UpdateAlphaWeapons() {
    if (CReplay::IsPlayingBack() || CCutsceneMgr::IsCutsceneProcessing()) return;
    auto* player = FindPlayerPed();
    if (!player || player->DyingOrDead()) {
        for (auto& charge : charges) Remove(charge);
        return;
    }
    const uint32 now = CTimer::GetTimeInMilliseconds();
    for (auto& charge : charges) {
        auto* object = Object(charge);
        if (!object) continue;
        UpdateCharge(charge, *object);
        if (int32(now - charge.detonateAt) >= 0) {
            if (CExplosion::AddExplosion(nullptr, player, EXPLOSION_MINE,
                                         object->GetPosition(), 0, Tuning().radius))
                Remove(charge);
        } else if (int32(now - charge.nextSparkAt) >= 0) {
            EmitFuseSparks(*object, FuseRemaining(charge, now), now);
            charge.nextSparkAt = now + Tuning().interval;
        }
    }
    if (!CollectionFeatures::ExtendedArsenal()) return;
    if (int32(now-nextScan) < 0) return;
    nextScan = now + 1000;
    for (auto& site : Sites()) {
        const int pickupIndex = CPickups::GetActualPickupIndex(site.pickup);
        if (pickupIndex >= 0 && CPickups::aPickUps[pickupIndex].m_eType != PICKUP_NONE) continue;
        site.pickup = -1;
        if ((player->GetPosition()-site.position).MagnitudeSqr() > 90.f*90.f) continue;
        bool spare = false;
        for (int i=0; i<Gta2kUpstateLimit(320,684); ++i)
            if (CPickups::aPickUps[i].m_eType == PICKUP_NONE) { spare = true; break; }
        if (!spare || !FreeObject()) return;
        const int model = CWeaponInfo::GetWeaponInfo(site.weapon)->m_nModelId;
        CColPoint hit{};
        CEntity* ground = nullptr;
        const auto top = site.position + CVector(0,0,8);
        if (!CWorld::ProcessVerticalLine(top, site.position.z-10.f, hit, ground,
                                         true, false, false, false, false, false, nullptr) ||
            hit.normal.z < .7f || !Load(model)) continue;
        site.pickup = CPickups::GenerateNewOne(hit.point+CVector(0,0,.65f),
                                              model,PICKUP_ON_STREET,site.ammo);
    }
}

void Re3ResetAlphaWeapons() {
    minigunSpins.clear();
    for (auto& charge : charges) Remove(charge);
    for (auto& site : Sites()) {
        if (site.pickup >= 0 && CPickups::GetActualPickupIndex(site.pickup) >= 0)
            CPickups::RemovePickUp(site.pickup);
        site.pickup = -1;
    }
    nextScan = 0;
}

bool Re3AlphaWeaponSuppressed(int weapon) {
    auto slot=WeaponBindings::Lookup(weapon);
    return slot && slot->suppressed;
}

int Re3AlphaWeaponIconBase(int weapon) {
    auto slot=WeaponBindings::Lookup(weapon);
    return slot ? slot->base : weapon;
}
const char* Re3AlphaWeaponIconName(int weapon) {
    auto slot=WeaponBindings::Lookup(weapon);
    return slot ? slot->icon.c_str() : nullptr;
}
const char* Re3AlphaWeaponIconFile() {
    const auto* bank=WeaponBindings::Asset("iconBank");
    if (!CollectionFeatures::WeaponEffects() || !bank) return nullptr;
    static std::string file;
    file = Gta2kUpstateFile(bank);
    return file.c_str();
}
