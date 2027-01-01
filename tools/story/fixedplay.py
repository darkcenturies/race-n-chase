"""Use VC's fixed clock and interpolate the camera and moving entities on the related Stories runtime."""
from pathlib import Path


def _once(text, anchor, new):
    if text.count(anchor) != 1:
        raise ValueError(f"Unexpected frame-step anchor: {anchor}")
    return text.replace(anchor, new)


def timer(text):
    # The next outer gameplay update takes the nominal interval, while later
    # updates inside streaming, restore and pause still read the wall clock.
    text = _once(text, "#ifdef FIX_BUGS\nvoid CTimer::Update(void)",
                 """bool rncFixedUpdate;
#ifdef FIX_BUGS
void CTimer::Update(void)""")
    text = _once(text, "static double frameTimeLogical = 0.0;", """static double frameTimeLogical = 0.0;
    const bool fixed = rncFixedUpdate;
    rncFixedUpdate = false;""")
    anchor = "// count frames as if we're running at 30 fps"
    return _once(text, anchor, """if (fixed) {
        dblUpdInMs = 1000.0 / 30.0;
        frameTime = dblUpdInMs * ms_fTimeScale;
    }
    """ + anchor)


def movable(header):
    """Reuse the VC rigid/skin history with LCS pool ownership and render calls."""
    for contract in ("FixedTarget", "FixedPedPose", "FixedRigidPose", "rw::interpolateRigid",
                     "target.matches(live)", "target.sameEntity(next)", "RpHAnimHierarchyUpdateMatrices"):
        if contract not in header:
            raise ValueError(f"Review fixed entity contract: {contract}")
    header = _once(header, "#pragma once", "")
    # rphanim.h is already included by main.cpp. Keep the helper types local
    # to this translation unit, separate from VC's external C++ symbols.
    header = _once(header, '#include "rphanim.h"', "")
    return header + r"""
namespace MovingPoses {
FixedPedPose pedestrians[NUMPEDS];
FixedRigidPose vehicles[NUMVEHICLES], objects[NUMOBJECTS];

int32 vehicleHandle(CVehicle *vehicle)
{
    auto *pool = CPools::GetVehiclePool();
    if (!vehicle || !pool) return -1;
    const int slot = pool->GetJustIndex_NoFreeAssert(vehicle);
    if (slot < 0 || slot >= pool->GetSize() || pool->GetSlot(slot) != vehicle) return -1;
    return pool->GetIndex(vehicle);
}

FixedTarget target(CPed *ped, int32 &transition)
{
    if (!ped || !ped->m_rwObject || ped->m_attachedTo ||
        RwObjectGetType(ped->m_rwObject) != rpCLUMP) return {};
    int32 parent = -1;
    if (ped->InVehicle()) {
        parent = vehicleHandle(ped->m_pMyVehicle);
        if (parent < 0) return {};
    }
    if (!ped->bVehExitWillBeInstant && (ped->EnteringCar() || ped->GetPedState() == PED_EXIT_CAR))
        transition = vehicleHandle(ped->m_pMyVehicle);
    auto *clump = ped->GetClump();
    auto *skin = IsClumpSkinned(clump) ? GetAnimHierarchyFromSkinClump(clump) : nil;
    return {RpClumpGetFrame(clump), skin, CPools::GetPedRef(ped), ped->GetModelIndex(), parent};
}

FixedTarget target(CVehicle *v, int32 &)
{
    if (!v || !v->m_rwObject) return {};
    return {rwObjectGetParent(v->m_rwObject), nil, CPools::GetVehicleRef(v), v->GetModelIndex(), int32(v->m_vehType)};
}

FixedTarget target(CObject *obj, int32 &)
{
    if (!obj || !obj->m_rwObject || obj->GetIsStatic() || obj->bIsPickup) return {};
    return {rwObjectGetParent(obj->m_rwObject), nil, CPools::GetObjectRef(obj), obj->GetModelIndex(), -1};
}

enum Action { Capture, Present, Restore };

// Always resolve slots again after drawing. Streaming can replace a frame,
// a model, or an entire pool entry between capture and restoration.
template<class Pool, class Pose, size_t N>
void visit(Pool *pool, Pose (&history)[N], Action action, bool cut, float alpha)
{
    const int count = pool ? Min(pool->GetSize(), int(N)) : 0;
    for (int i = 0; i < count; ++i) {
        int32 transition = -1;
        const FixedTarget live = target(pool->GetSlot(i), transition);
        if (action == Capture) history[i].capture(live, cut, transition);
        else if (action == Present) history[i].apply(live, alpha);
        else history[i].restore(live);
    }
}

void visitAll(Action action, bool cut, float alpha)
{
    visit(CPools::GetVehiclePool(), vehicles, action, cut, alpha);
    visit(CPools::GetPedPool(), pedestrians, action, cut, alpha);
    visit(CPools::GetObjectPool(), objects, action, cut, alpha);
}

struct Scope {
    bool active;
    explicit Scope(const FixedGameplay &game) : active(game.active() && !game.stalled()) {
        if (active) visitAll(Present, false, game.renderAlpha());
    }
    ~Scope() {
        if (active) visitAll(Restore, false, 0.0f);
    }
};
}
}
"""


def main(text, fixed, pose_header):
    # The camera history and interpolation come from the pinned VC header.
    # Its timer presentation struct has no consumer in the legacy ABI.
    begin = fixed.index("// Carry fractional milliseconds")
    end = fixed.index("CPointLights::NumLights = game.tickLights;", begin)
    fixed = fixed[:begin] + fixed[end:]
    fixed = _once(fixed, "CTimer::Presentation() = {-1, 1.0f, 0};", "")
    fixed = _once(fixed, "#pragma once", "#include <chrono>")
    if "CTimer::Presentation" in fixed or "rw::interpolateRigid" not in fixed:
        raise ValueError("Review fixed camera contract")
    fixed = _once(fixed, "class FixedGameplay", '#include "Pools.h"\nnamespace {\nclass FixedGameplay')
    fixed += movable(pose_header)
    start = text.index("void\nIdle(void *arg)\n{")
    first = text.index("\tCTimer::Update();", start)
    last = text.index("\tSetLightsWithTimeOfDayColour(Scene.world);", first)
    tick = text[first:last]
    if tick.count("CGame::Process();") != 1 or tick.count("CTimer::Update();") != 1:
        raise ValueError("Unexpected game tick")
    # Keep every early return in the original function, including load, demo
    # and frontend transitions, and restore the camera even on draw failure.
    tick = tick.replace("return;", "return false;")
    render = _once(text[last:], '\t\ttbEndTimer("CnstrRenderList");',
                   '\t\ttbEndTimer("CnstrRenderList");\n\t\tMovingPoses::Scope worldPose(gameplay);')
    return text[:start] + fixed + """
extern bool rncFixedUpdate;
static bool rncCanStep(void)
{
    return !FrontEndMenuManager.m_PrefsFrameLimiter && !FrontEndMenuManager.m_bMenuActive
        && !FrontEndMenuManager.m_bGameNotLoaded && !CTimer::GetIsPaused()
        // Scripted sequences need the same logical step. At uncapped rates
        // their millisecond timer can otherwise stall for thousands of ticks.
        && !CReplay::IsPlayingBack() && Scene.camera && RwCameraGetFrame(Scene.camera);
}
""" + text[start:first] + """
    static FixedGameplay gameplay;
    auto runTick = [&](bool fixed) -> bool {
        rncFixedUpdate = fixed;
""" + tick + """
        return true;
    };
    if (arg && rncCanStep()) {
        using namespace std::chrono;
        const auto now = duration_cast<nanoseconds>(steady_clock::now().time_since_epoch());
        const unsigned steps = gameplay.begin(now.count(), RwCameraGetFrame(Scene.camera));
        if (!steps) {
            tbInit();
            CSprite2d::InitPerFrame();
            CFont::InitPerFrame();
        }
        for (unsigned i=0; i<steps; ++i) {
            if (i) CShadows::ShadowsStoredToBeRendered = 0;
            if (!runTick(true)) { gameplay.reset(); return; }
            if (!rncCanStep()) { gameplay.reset(); break; }
            const bool cut = gameplay.capture(RwCameraGetFrame(Scene.camera), TheCamera.Get_Just_Switched_Status());
            MovingPoses::visitAll(MovingPoses::Capture, cut, 0.0f);
        }
    } else {
        gameplay.reset();
        if (!runTick(false)) return;
    }
    FixedGameplay::RenderScope presentation(gameplay);
    double phaseStart, phaseMs;
""" + render


def patch(key: str, root: Path) -> None:
    if key != "openlcs":
        return
    base = Path(__file__).resolve().parents[2] / "build/unified-vc"
    header, = base.glob("reVC-*/src/core/Fixed30.h")
    fixed = header.read_text(encoding="latin1")
    poses = header.with_name("FixedPedPose.h").read_text(encoding="latin1")
    core = root / "src/core"
    changes = {}
    for filename, apply in (("Timer.cpp", timer), ("main.cpp", lambda t: main(t, fixed, poses))):
        path = core / filename
        source = path.read_bytes()
        updated = apply(source.decode("latin1").replace("\r\n", "\n"))
        if b"\r\n" in source:
            updated = updated.replace("\n", "\r\n")
        changes[path] = updated.encode("latin1")
    for path, data in changes.items():
        path.write_bytes(data)
