"""Route the common rigid-body equations in a disposable source tree to Motion.cpp."""
from pathlib import Path


# Keep the C++ object layout, flags and matrix access local. Passing the three
# components explicitly also works when a native vector has extra alignment.
_BRIDGE = """\
static inline RncMotionVector motionRead(const CVector& v)
{
    RncMotionVector result = {v.x, v.y, v.z};
    return result;
}

static inline void motionWrite(CVector& v, RncMotionVector result)
{
    v.x = result.x;
    v.y = result.y;
    v.z = result.z;
}

static inline void motionMove(CVector& position, const CVector& speed, float dt)
{
    RncMotionVector p = motionRead(position);
    RncMotionIntegrate(&p, motionRead(speed), dt);
    motionWrite(position, p);
}

static inline CVector motionTurn(CVector& right, CVector& forward, CVector& up,
                                 const CVector& spin, float dt)
{
    RncMotionVector r = motionRead(right), f = motionRead(forward), u = motionRead(up), delta;
    RncMotionRotate(&r, &f, &u, motionRead(spin), dt, &delta);
    motionWrite(right, r);
    motionWrite(forward, f);
    motionWrite(up, u);
    return CVector(delta.x, delta.y, delta.z);
}

static inline void motionPush(CVector& target, const CVector& force, float mass)
{
    RncMotionVector speed = motionRead(target);
    RncMotionImpulse(&speed, motionRead(force), mass);
    motionWrite(target, speed);
}

static inline void motionTwist(CVector& target, const CVector& force, const CVector& point,
                               const CVector& centre, float inertia)
{
    RncMotionVector speed = motionRead(target);
    RncMotionTorque(&speed, motionRead(force), motionRead(point), motionRead(centre), inertia);
    motionWrite(target, speed);
}

static inline CVector motionPoint(const CVector& speed, const CVector& spin, const CVector& slide,
                                  const CVector& twist, const CVector& radius, int angularFirst)
{
    RncMotionVector v;
    RncMotionPointSpeed(&v, motionRead(speed), motionRead(spin), motionRead(slide),
                        motionRead(twist), motionRead(radius), angularFirst);
    return CVector(v.x, v.y, v.z);
}

static inline void motionFriction(CVector& speed, CVector& spin, CVector& slide, CVector& twist)
{
    RncMotionVector v = motionRead(speed), w = motionRead(spin);
    RncMotionVector dv = motionRead(slide), dw = motionRead(twist);
    RncMotionFriction(&v, &w, &dv, &dw);
    motionWrite(speed, v);
    motionWrite(spin, w);
    motionWrite(slide, dv);
    motionWrite(twist, dw);
}

"""


def _once(text: str, old: str, new: str) -> str:
    if text.count(old) != 1:
        raise ValueError(f"Unexpected motion source: expected one {old!r}")
    return text.replace(old, new)


def _classic(text: str, indent: str) -> str:
    text = _once(text, "GetMatrix().Translate(m_vecMoveSpeed * CTimer::GetTimeStep());",
                 "motionMove(GetMatrix().GetPosition(), m_vecMoveSpeed, CTimer::GetTimeStep());")
    rotation = ("\n" + indent).join([
        "CVector turnvec = m_vecTurnSpeed*CTimer::GetTimeStep();",
        "GetRight() += CrossProduct(turnvec, GetRight());",
        "GetForward() += CrossProduct(turnvec, GetForward());",
        "GetUp() += CrossProduct(turnvec, GetUp());",
    ])
    text = _once(text, rotation,
                 "motionTurn(GetRight(), GetForward(), GetUp(), m_vecTurnSpeed, CTimer::GetTimeStep());")
    for suffix in ("Speed", "Friction"):
        text = _once(text, f"m_vecMove{suffix} += CVector(jx, jy, jz)*(1.0f/m_fMass);",
                     f"motionPush(m_vecMove{suffix}, CVector(jx, jy, jz), m_fMass);")
        text = _once(text,
                     "CVector turnimpulse = CrossProduct(CVector(px, py, pz)-com, CVector(jx, jy, jz));\n"
                     f"\tm_vecTurn{suffix} += turnimpulse*(1.0f/m_fTurnMass);",
                     f"motionTwist(m_vecTurn{suffix}, CVector(jx, jy, jz), CVector(px, py, pz), com, m_fTurnMass);")
    return _once(text, "return m_vecMoveSpeed + m_vecMoveFriction + CrossProduct(m_vecTurnFriction + m_vecTurnSpeed, r);",
                 "return motionPoint(m_vecMoveSpeed, m_vecTurnSpeed, m_vecMoveFriction, m_vecTurnFriction, r, 0);")


def _extended(text: str) -> str:
    text = _once(text, """\
        GetMatrix().tx += m_vecMoveSpeed.x * CTimer::GetTimeStep();
        GetMatrix().ty += m_vecMoveSpeed.y * CTimer::GetTimeStep();
        GetMatrix().tz += m_vecMoveSpeed.z * CTimer::GetTimeStep();""",
                 "        motionMove(GetMatrix().GetTranslate(), m_vecMoveSpeed, CTimer::GetTimeStep());")
    # Keep pivot correction after the basis update, using the same angular step.
    start = text.index("        CVector vecTurnSpeed = m_vecTurnSpeed * CTimer::GetTimeStep();")
    end = text.index("        GetMatrix().zz += vec.z;", start) + len("        GetMatrix().zz += vec.z;")
    text = text[:start] + """\
        const CVector vecTurnSpeed = motionTurn(GetMatrix().GetRight(), GetMatrix().GetForward(),
                                                 GetMatrix().GetUp(), m_vecTurnSpeed, CTimer::GetTimeStep());""" + text[end:]
    text = _once(text, "vec = CrossProduct(vecTurnSpeed, Multiply3x3(GetMatrix(), -m_vecCOM));",
                 "CVector vec = CrossProduct(vecTurnSpeed, Multiply3x3(GetMatrix(), -m_vecCOM));")
    for suffix in ("Speed", "Friction"):
        for combined in (False, True):
            force = "vecTempForce" if combined else "vecForce"
            inertia = "fTurnMass" if combined or suffix == "Friction" else "m_fTurnMass"
            pad = "        " if combined else "    "
            text = _once(text, f"\n{pad}{force} /= m_fMass;\n{pad}m_vecMove{suffix} += {force};",
                         f"\n{pad}motionPush(m_vecMove{suffix}, {force}, m_fMass);")
            text = _once(text, f"\n{pad}vecForce = CrossProduct(vecOffset - vecCOM, vecForce) / {inertia};\n"
                         f"{pad}m_vecTurn{suffix} += vecForce;",
                         f"\n{pad}motionTwist(m_vecTurn{suffix}, vecForce, vecOffset, vecCOM, {inertia});")
    return _once(text,
                 "return CrossProduct(m_vecTurnSpeed + m_vecTurnFriction, vecOffset - vecCOM) + m_vecMoveSpeed + m_vecMoveFriction;",
                 "return motionPoint(m_vecMoveSpeed, m_vecTurnSpeed, m_vecMoveFriction, m_vecTurnFriction, vecOffset - vecCOM, 1);")


def patch(key: str, root: Path) -> None:
    if key not in {"iii", "vc", "openlcs", "sa"}:
        raise ValueError(f"Unsupported motion source: {key}")
    extended = key == "sa"
    path = root / ("src/Game/Core/Physical.cpp" if extended else "src/entities/Physical.cpp")
    raw = path.read_bytes()
    text = raw.decode("latin1").replace("\r\n", "\n")
    if '#include "Motion.h"' in text:
        if _BRIDGE not in text:
            raise ValueError("Incomplete motion bridge")
        return
    text = _once(text, '#include "Physical.h"', '#include "Physical.h"\n#include "Motion.h"')
    anchor = "void CPhysical::ApplyMoveForce(CVector vecForce)" if extended else "CVector\nCPhysical::GetSpeed(const CVector &r)"
    text = _once(text, anchor, _BRIDGE + anchor)
    text = _extended(text) if extended else _classic(text, "\t" if key == "iii" else "\t\t")
    gravity = "PHYSICAL_GRAVITY" if extended else "GRAVITY"
    acceleration = f"CTimer::GetTimeStep() * {gravity}" if extended else f"{gravity} * CTimer::GetTimeStep()"
    text = _once(text, f"m_vecMoveSpeed.z -= {acceleration};",
                 f"m_vecMoveSpeed.z = RncMotionGravity(m_vecMoveSpeed.z, {gravity}, CTimer::GetTimeStep());")
    friction = ("\n" + ("    " if extended else "\t")).join([
        "m_vecMoveSpeed += m_vecMoveFriction;",
        "m_vecTurnSpeed += m_vecTurnFriction;",
        "m_vecMoveFriction = CVector(0.0f, 0.0f, 0.0f);",
        "m_vecTurnFriction = CVector(0.0f, 0.0f, 0.0f);",
    ])
    text = _once(text, friction,
                 "motionFriction(m_vecMoveSpeed, m_vecTurnSpeed, m_vecMoveFriction, m_vecTurnFriction);")
    src = root / "src"
    if extended:
        _edit_pose(src / "Game/Core/FrameSteps.cpp", _stepped)
    elif key == "iii":
        _edit_pose(src / "core/main.cpp", _logical)
    elif key == "vc":
        _edit_pose(src / "core/FixedWorld.cpp", _fixed)
    else:
        _edit_pose(src / "core/main.cpp", _stories)
        _edit_pose(src / "vehicles/Bike.cpp", _bike)
    path.write_bytes(text.replace("\n", "\r\n" if b"\r\n" in raw else "\n").encode("latin1"))


def _edit_pose(path, update):
    raw = path.read_bytes()
    text = raw.decode("latin1").replace("\r\n", "\n")
    new = update(text)
    if new == text:
        raise ValueError(f"No presentation bindings in {path}")
    if b"\r\n" in raw:
        new = new.replace("\n", "\r\n")
    path.write_bytes(new.encode("latin1"))


def _logical(text):
    # The logical-frame port already follows the vehicle, but always seats the
    # passenger using the last step's offset. Blend only continuous seat pairs.
    tag = "static void\nSnapshotEntity(CPhysical *ent, float)"
    text = _once(text, tag, """#include "Pools.h"
#include "MotionPose.h"
struct RncSeat {
    int32 occupant, vehicle;
};
static RncSeat rncSeats[NUMPEDS];
static RncSeat *rncSeat(CPed *ped)
{
    CPedPool *pool = CPools::GetPedPool();
    if (!pool) return nil;
    int i = pool->GetJustIndex_NoFreeAssert(ped);
    return i >= 0 && i < NUMPEDS && i < pool->GetSize() && pool->GetSlot(i) == ped ? &rncSeats[i] : nil;
}

static RncMotionFrame rncFrame(const CMatrix &m)
{
    return rnc_motion::frame(m.GetRight(), m.GetForward(), m.GetUp(), m.GetPosition());
}

""" + tag)
    tag = "ent->m_prevMatrix.CopyOnlyMatrix(ent->GetMatrix());\n\tent->m_bPrevMatrixValid = true;"
    text = _once(text, tag, tag + """
    if (ent->IsPed()) {
        CPed *ped = (CPed *)ent;
        if (RncSeat *seat = rncSeat(ped)) {
            seat->occupant = CPools::GetPedRef(ped);
            seat->vehicle = ped->bInVehicle && ped->m_pMyVehicle ? CPools::GetVehicleRef(ped->m_pMyVehicle) : -1;
        }
    }""")
    return _once(text, "DrawEntityAt(ent, veh->GetMatrix() * inVehicle);", """CMatrix presented = veh->GetMatrix() * inVehicle;
        CPed *ped = (CPed *)ent;
        RncSeat *seat = rncSeat(ped);
        if (seat && ped->bInVehicle && ent->m_bPrevMatrixValid && veh->m_bPrevMatrixValid &&
            seat->occupant == CPools::GetPedRef(ped) && seat->vehicle == CPools::GetVehicleRef(veh))
            rnc_motion::follow(presented.GetPosition(), ent->m_prevMatrix.GetPosition(), ent->GetPosition(),
                rncFrame(veh->m_prevMatrix), rncFrame(veh->m_realMatrix), rncFrame(veh->GetMatrix()), t);
        DrawEntityAt(ent, presented);""")


def _fixed_pose(text):
    # Called after both root poses have been applied. Do not retain frame
    # pointers or alter the saved transforms used for exact restoration.
    text = _once(text, "bool paired = false;", "bool paired = false;\n    bool steadyParent = false;")
    tag = "target = next;"
    text = _once(text, tag, "steadyParent = paired && target.parent == next.parent;\n        " + tag)
    tag = "bool restore(FixedTarget live)"
    return _once(text, tag, """bool presented(FixedTarget live) const
    {
        return applied && steadyParent && target.matches(live);
    }

    template<class ChildPose>
    void carry(FixedTarget live, ChildPose &child, FixedTarget passenger, float alpha) const
    {
        if (!presented(live) || live.handle != passenger.parent || !child.presented(passenger)) return;
        child.follow(passenger.root, previous.root, current.root, *RwFrameGetMatrix(live.root), alpha);
    }

    void follow(RwFrame *root, const RwMatrix &a, const RwMatrix &b, const RwMatrix &draw, float alpha)
    {
        if (rnc_motion::follow(RwFrameGetMatrix(root)->pos, previous.root.pos, current.root.pos,
                rnc_motion::model(a), rnc_motion::model(b), rnc_motion::model(draw), alpha))
            RwFrameUpdateObjects(root);
    }

    """ + tag)


def _fixed(text):
    base = Path(__file__).resolve().parents[2] / "build/unified-vc"
    header, = base.glob("reVC-*/src/core/FixedPedPose.h")
    pose = _once(header.read_text("latin1"), "#pragma once", "")
    text = _once(text, '#include "FixedPedPose.h"', '#include "MotionPose.h"\n' + _fixed_pose(pose))
    return _once(text, "else pedestrians[i].apply(live, alpha);", """else if (pedestrians[i].apply(live, alpha) && vp && live.parent >= 0) {
            CVehicle *v = CPools::GetVehicle(live.parent);
            if (v) {
                int slot = vp->GetJustIndex(v);
                if (slot >= 0 && slot < NUMVEHICLES)
                    vehicles[slot].pose.carry(target(v), pedestrians[i], live, alpha);
            }
        }""")


def _stepped(text):
    # The stepped renderer already captures per-bone matrices in world space.
    # Shift the entire skeleton, model and game matrix by the same correction.
    text = '#include "MotionPose.h"\n' + text
    tag = "struct EntityRecord\n{"
    text = _once(text, tag, tag + """
    CEntity *seat;
    bool continuous;
    bool carried;""")
    tag = "pRecord->pObject = pObject;"
    text = _once(text, tag, tag + """
    if (pEntity->GetIsTypePed() && ((CPed *)pEntity)->m_nPedFlags.bInVehicle)
        pRecord->seat = ((CPed *)pEntity)->m_pMyVehicle;""")
    tag = "const CVector movement = pBefore || bJump"
    text = _once(text, tag, """pRecord->continuous = pBefore && !bJump &&
        before.frames.items[pBefore->firstFrame].pFrame == pFrames[0].pFrame;
    pRecord->carried = pRecord->continuous && pRecord->seat && pRecord->seat == pBefore->seat;
    """ + tag)
    tag = "static void MoveEntities(float alpha)"
    text = _once(text, tag, """static RncMotionFrame rncFrame(const Place &place)
{
    return rnc_motion::frame(place.axis[0], place.axis[1], place.axis[2], place.pos);
}

static CVector rncSeatCorrection(StepRecords &step, const EntityRecord &entity,
                                 const FrameRecord &child, float alpha)
{
    const CVector none(0.0f, 0.0f, 0.0f);
    if (!entity.carried || !child.bMoved) return none;
    const int32 slot = *FindEntity(step, entity.seat);
    if (!slot) return none;
    const EntityRecord &vehicle = step.entities.items[slot - 1];
    if (!vehicle.continuous) return none;
    const FrameRecord &parent = step.frames.items[vehicle.firstFrame];
    if (!parent.bMoved) return none;
    Place draw;
    PlaceBetween(&draw, parent.from, parent.to, alpha);
    CVector point;
    if (!rnc_motion::follow(point, child.from.pos, child.to.pos, rncFrame(parent.from),
                            rncFrame(parent.to), rncFrame(draw), alpha)) return none;
    return point - Between(child.from.pos, child.to.pos, alpha);
}

""" + tag)
    tag = "FrameRecord *pFrames = step.frames.items + entity.firstFrame;\n        for"
    text = _once(text, "        " + tag, """        FrameRecord *pFrames = step.frames.items + entity.firstFrame;
        const CVector shift = rncSeatCorrection(step, entity, pFrames[0], alpha);
        for""")
    # Include stationary world-space bones in restore if their parent moved.
    text = _once(text, "place.bMoved = !SamePlace(place.from, place.to);",
                 "place.bMoved = (pRecord->carried && pFrames[0].bMoved) || !SamePlace(place.from, place.to);")
    for destination in ("&modelling", "&entity.pBones[i]", "entity.pMats[i]"):
        tag = f"WritePlace({destination}, place);"
        condition = "entity.carried && frame.parent < 0" if destination == "&modelling" else "entity.carried"
        text = _once(text, tag, f"if ({condition}) place.pos += shift;\n                " + tag)
    return text


def _bike(text):
    # Evaluate contact-driven turns once per gameplay step. Keep the native
    # fallback for cutscenes, menus, replay and any frame outside the fixed path.
    import re
    anchor = "void\nCBike::PreRender(void)"
    start = text.index("\t// Wheel rotation\n", text.index(anchor))
    end = text.index("\t// Front fork\n", start)
    calc = text[start:end]
    if calc.count("ProcessWheelRotation(") != 2 or calc.count("m_aWheelRotation[") != 2:
        raise ValueError("Check bike wheel integration")
    calc = re.sub(r"(?<!->)\b(m_\w+|GetMatrix|GetForward|GetSpeed|ProcessWheelRotation)\b", r"bike->\1", calc)
    text = text[:start] + "\tif (!rncFixedWheels) rncAdvanceWheels(this);\n\n" + text[end:]
    return _once(text, anchor, """bool rncFixedWheels;
void rncAdvanceWheels(CBike *bike)
{
    CVehicleModelInfo *mi = (CVehicleModelInfo*)CModelInfo::GetModelInfo(bike->GetModelIndex());
    CColModel *colModel = mi ? mi->GetColModel() : nil;
    if (!colModel || !colModel->lines) return;
""" + calc + "}\n\n" + anchor)


def _stories(text):
    # Reuse the same signed wheel turns, wrapped rotor turns and suspension
    # channels as the fixed world renderer. Its header must match fixedplay.
    base = Path(__file__).resolve().parents[2] / "build/unified-vc"
    header, = base.glob("reVC-*/src/core/FixedWheels.h")
    wheels = header.read_text("latin1")
    wheels = wheels[wheels.index("struct FixedWheels"):]
    world = header.with_name("FixedWorld.cpp").read_text("latin1")
    wheels += world[world.index("template<class T>\nFixedWheels readWheels"):
                    world.index("// Resolve every slot again on exit:")]
    text = _fixed_pose(text)
    text = _once(text, '#include "Pools.h"\nnamespace {\nclass FixedGameplay', """#include "Pools.h"
#include "Bike.h"
#include "MotionPose.h"
extern bool rncFixedWheels;
extern void rncAdvanceWheels(CBike *bike);
namespace {
class FixedGameplay""")
    tag = "void visitAll(Action action, bool cut, float alpha)"
    text = _once(text, tag, wheels + """
struct PartHistory {
    FixedWheels previous, current, saved;
    bool leanClean;
    CMatrix lean;
};
PartHistory parts[NUMVEHICLES];

void visitVehicles(Action action, bool cut, float alpha)
{
    if (action == Present) rncFixedWheels = true;
    if (action == Restore) rncFixedWheels = false;
    auto *pool = CPools::GetVehiclePool();
    const int count = pool ? Min(pool->GetSize(), int(NUMVEHICLES)) : 0;
    for (int i = 0; i < count; ++i) {
        CVehicle *v = pool->GetSlot(i);
        int32 unused = -1;
        const FixedTarget live = target(v, unused);
        PartHistory &h = parts[i];
        if (action == Capture) {
            vehicles[i].capture(live, cut);
            if (!live.root) continue;
            h.previous = h.current;
            if (v->IsCar()) h.current = readWheels(static_cast<CAutomobile*>(v));
            else if (v->IsBike()) {
                CBike *bike = static_cast<CBike*>(v);
                rncAdvanceWheels(bike);
                h.current = readBike(bike);
            }
            continue;
        }
        const bool restore = action == Restore;
        if (!(restore ? vehicles[i].restore(live) : vehicles[i].apply(live, alpha))) continue;
        if (v->IsCar()) {
            CAutomobile *car = static_cast<CAutomobile*>(v);
            if (!restore) h.saved = readWheels(car);
            writeWheels(car, restore ? h.saved : h.previous.sample(h.current, alpha, car->IsRealHeli()));
        } else if (v->IsBike()) {
            CBike *bike = static_cast<CBike*>(v);
            if (!restore) {
                h.saved = readBike(bike);
                h.leanClean = bike->bLeanMatrixClean;
                if (h.leanClean) h.lean = bike->m_leanMatrix;
            }
            FixedWheels sample = restore ? h.saved : h.previous.sample(h.current, alpha, false);
            writeWheels(bike, sample);
            bike->m_fWheelAngle = sample.fork;
            bike->m_fLeanLRAngle = sample.lean;
            bike->bLeanMatrixClean = restore && h.leanClean;
            if (bike->bLeanMatrixClean) bike->m_leanMatrix = h.lean;
        }
    }
}

void seatPassengers(float alpha)
{
    auto *peds = CPools::GetPedPool();
    auto *cars = CPools::GetVehiclePool();
    if (!peds || !cars) return;
    for (int i = 0; i < peds->GetSize() && i < NUMPEDS; ++i) {
        CPed *p = peds->GetSlot(i);
        if (!p || !p->InVehicle()) continue;
        int32 unused = -1;
        FixedTarget live = target(p, unused);
        if (!live.root || live.parent < 0) continue;
        CVehicle *v = CPools::GetVehicle(live.parent);
        if (!v) continue;
        int slot = cars->GetJustIndex(v);
        if (slot >= 0 && slot < NUMVEHICLES)
            vehicles[slot].carry(target(v, unused), pedestrians[i], live, alpha);
    }
}

""" + tag)
    text = _once(text, "visit(CPools::GetVehiclePool(), vehicles, action, cut, alpha);",
                 "visitVehicles(action, cut, alpha);")
    tag = "visit(CPools::GetPedPool(), pedestrians, action, cut, alpha);"
    return _once(text, tag, tag + "\n    if (action == Present) seatPassengers(alpha);")
