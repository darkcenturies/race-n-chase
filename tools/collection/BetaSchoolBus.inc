// The E3 bus has a single stair door. Its two seat dummies coincide.
// Keep authoritative ownership in CVehicle, and only track movement here.
namespace BetaSchoolBus {
bool Active(CVehicle *v)
{
    return v && v->GetModelIndex() == MI_BUS && CollectionFeatures::BetaStory();
}

CVector Steps()
{
    return CVector(1.49f, 1.245f, -0.15f);
}

enum Stage { Seated, ClearedSteps, Boarding, Leaving };
struct Journey {
    int32 ped, bus;
    uint32 start;
    Stage stage;
    bool refreshPose;
};

static Journey &Trip(CPed *p, CVehicle *v)
{
    static Journey trips[NUMPEDS];
    int32 ref = CPools::GetPedRef(p);
    Journey &j = trips[CPools::GetPedPool()->GetJustIndex(p)];
    int32 bus = CPools::GetVehicleRef(v);
    if (j.ped != ref || j.bus != bus)
        j = {ref, bus, 0, Seated, false};
    return j;
}

// The E3 climb reaches the landing at 1.25 s. The remaining second of
// the coach clip turns down the aisle. Keep the reservation until AddPassenger.
void ClearSteps(CPed *p, CVehicle *v)
{
    if (p->m_objective != OBJECTIVE_ENTER_CAR_AS_PASSENGER ||
        p->m_pVehicleAnim->currentTime < 1.25f ||
        v->m_nNumPassengers + v->m_nNumGettingIn >= v->m_nNumMaxPassengers)
        return;

    Journey &j = Trip(p, v);
    if (j.stage == ClearedSteps) return;
    j.stage = ClearedSteps;
    v->m_nGettingInFlags &= ~CAR_DOOR_FLAG_RF;
}

bool ReleasedSteps(CPed *p, CVehicle *v)
{
    if (!Active(v)) return false;
    Journey &j = Trip(p, v);
    if (j.stage != ClearedSteps) return false;
    // The next passenger can already own the flag on finish or cancellation.
    j.stage = Seated;
    return true;
}

static bool WantsExit(CPed *p)
{
#ifdef VC_PED_PORTS
    if (p->m_objective == OBJECTIVE_LEAVE_CAR_AND_DIE) return true;
#endif
    return p->m_objective == OBJECTIVE_LEAVE_CAR || p->m_objective == OBJECTIVE_FLEE_CAR;
}

bool HoldDoor(CVehicle *v)
{
    if (!Active(v)) return false;
    if (v->m_nNumGettingIn || (v->m_nGettingOutFlags & CAR_DOOR_FLAG_RF)) return true;
    for (auto *p : v->pPassengers)
        if (p && WantsExit(p)) return true;
    return false;
}

static int Slot(CPed *p, CVehicle *v)
{
    for (int i = 0; i < v->m_nNumMaxPassengers; ++i)
        if (v->pPassengers[i] == p) return i;
    return -1;
}

static CVector Seat(int i)
{
    // Every other 0.71-unit bench, filling pairs from back to front.
    return CVector(i % 2 ? -0.67f : 0.67f, -4.505f + (i / 2) * 1.42f, 0.52f);
}

static float Smooth(float x)
{
    x = Clamp(x, 0.0f, 1.0f);
    return x*x*(3.0f - 2.0f*x);
}

static void Walk(CPed *p, Journey &j, Stage stage)
{
    j.start = CTimer::GetTimeInMilliseconds();
    j.stage = stage;
    p->m_pVehicleAnim = CAnimManager::BlendAnimation(p->GetClump(), p->m_animGroup, ANIM_STD_WALK,
                                                    stage == Boarding ? 100.0f : 4.0f);
    p->m_pVehicleAnim->Start(0.0f);
    p->m_pVehicleAnim->speed = 1.22f;
}

bool Enter(CPed *p, CVehicle *v, bool stairs)
{
    if (!Active(v)) return false;
    Journey &j = Trip(p, v);
    j.stage = Seated;
    j.refreshPose = stairs;
    if (stairs && Slot(p, v) >= 0)
        Walk(p, j, Boarding);
    return true;
}

static const float speed = 1.65f;
static const float landing = 0.92f;

bool ApproachExit(CPed *p, CVehicle *v)
{
    int i = Slot(p, v);
    if (i < 0) return true;
    Journey &j = Trip(p, v);
    if (j.stage == Boarding) return false;
    if (j.stage != Leaving) {
        for (auto *other : v->pPassengers)
            if (other && other != p && Trip(other, v).stage == Leaving) return false;
        Walk(p, j, Leaving);
    }
    if ((CTimer::GetTimeInMilliseconds() - j.start) * 0.001f < 0.48f + (landing - Seat(i).y) / speed)
        return false;
    if ((v->m_nGettingOutFlags & CAR_DOOR_FLAG_RF) || !v->IsRoomForPedToLeaveCar(CAR_DOOR_RF, nil))
        return false;
    j.stage = Seated;
    return true;
}

static void Sit(CPed *p, Journey &j)
{
    j.stage = Seated;
    p->m_pVehicleAnim = CAnimManager::BlendAnimation(p->GetClump(), ASSOCGRP_STD, ANIM_STD_CAR_SIT_P, 5.0f);
    p->StopNonPartialAnims();
}

bool Position(CPed *p, CVehicle *v)
{
    if (!Active(v)) return false;
    Journey &j = Trip(p, v);
    if (j.refreshPose) {
        // The climb's last pose still contains the entire stair displacement.
        // Consume it once, after the animation callback has returned, before
        // applying the vehicle-relative walk or driver transform.
        j.refreshPose = false;
        p->bChangedSeat = false;
        if (p->m_pVehicleAnim) {
            p->m_pVehicleAnim->SetBlend(1.0f, 0.0f);
            RpAnimBlendClumpApplyAnimations(p->GetClump());
        }
    }
    int i = Slot(p, v);
    if (i < 0) return false; // Driver uses the steering wheel attachment.
    p->bChangedSeat = false;
    CVector pos = Seat(i);
    float angle = 0.0f;
    float t = (CTimer::GetTimeInMilliseconds() - j.start) * 0.001f;
    if (j.stage == Leaving && !WantsExit(p)) {
        Sit(p, j);
    }
    if (j.stage == Boarding) {
        float travel = -pos.y / speed;
        float turn = Smooth((t - travel + 0.14f) / 0.62f);
        if (t >= travel + 0.48f) {
            Sit(p, j);
        } else {
            angle = (pos.x > 0 ? -PI : PI) * (1.0f - turn);
            pos.x *= turn;
            pos.y = Max(pos.y, -speed * t);
            pos.z += (0.84f - pos.z) * (1.0f - Smooth((turn - 0.5f) * 2.0f));
        }
    } else if (j.stage == Leaving) {
        float turn = Smooth(t / 0.48f);
        pos.x *= 1.0f - turn;
        pos.y = Min(landing, pos.y + speed * Max(t - 0.48f, 0.0f));
        pos.z += (0.84f - pos.z) * Smooth(t / 0.3f);
    }
    CMatrix mat(v->GetMatrix());
    mat.GetPosition() += Multiply3x3(mat, pos);
    CMatrix facing;
    facing.SetRotateZ(angle);
    mat = mat * facing;
    p->m_fRotationCur = v->GetForward().Heading() + angle;
    p->SetMatrix(mat);
    return true;
}
}
