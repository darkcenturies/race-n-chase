// Integrated re3 adapter. Never change pooled car sizes or save records.
#include "Object.h"
#include "Collision.h"
#include <windows.h>
#include <unordered_map>
#include <vector>
#include "VehicleDynamics.h"
#include "VehicleAudio.h"

extern RpGeometry* Re3CopyVehicleGeometry(RpGeometry*);
namespace VehicleDynamics {
#include "VehicleSettings.inc"
static bool GlassEnabled()
{
    return CollectionFeatures::VehicleDynamicsEnabled() && Config().glass;
}

static Class Category(CVehicle& car)
{
    switch(car.pHandling->nIdentifier) {
    case HANDLING_RHINO: case HANDLING_RCBANDIT: case HANDLING_DODO:
    case HANDLING_DEADDODO: case HANDLING_AIRTRAIN: case HANDLING_TRAIN:
    case HANDLING_HELI: return Off;
    case HANDLING_INFERNUS: case HANDLING_CHEETAH: return Super;
    case HANDLING_STINGER: case HANDLING_BANSHEE: case HANDLING_YAKUZA: return Sports;
    case HANDLING_STALLION: case HANDLING_DIABLOS: return Muscle;
    case HANDLING_ESPERANT: case HANDLING_IDAHO: case HANDLING_YARDIE: return Classic;
    case HANDLING_PATRIOT: case HANDLING_LANDSTAL: case HANDLING_BOBCAT:
    case HANDLING_BFINJECT: case HANDLING_COLUMB: return SUV;
    case HANDLING_SENTINEL: case HANDLING_MAFIA: case HANDLING_STRETCH: return Luxury;
    case HANDLING_BUS: case HANDLING_COACH: return Bus;
    default:
        if(car.m_fMass >= 3000.f) return Truck;
        return car.pHandling->Flags & HANDLING_IS_VAN ? Van : Sedan;
    }
}

static Tune Tuning(CVehicle& car, Class& type)
{
    type = Category(car);
    if(type != Off && Settings()) {
        char value[24];
        auto name = CModelInfo::GetModelInfo(car.GetModelIndex())->GetModelName();
        char id[16];
        _snprintf_s(id, sizeof id, _TRUNCATE, "%d", int(car.GetModelIndex()));
        if(GetPrivateProfileStringA("Classes", id, "", value, sizeof value, Settings()) ||
           GetPrivateProfileStringA("Classes", name, "", value, sizeof value, Settings())) {
            const char* names[] = {"off","super","sports","muscle","suv","luxury","sedan","van","truck","bus","70s"};
            for(unsigned i=0; i<ARRAY_SIZE(names); ++i)
                if(!_stricmp(value, names[i])) type = Class(i);
        }
    }
    // Launch fraction and crash thresholds are RnC tuning in re3 units.
    if(type == Off) return {0, 1.f, 0.f};
    unsigned base = car.m_fMass >= 3000.f ? 1800 :
        type == Muscle || type == Classic ? 1200 : type == Super || type == Sports ? 500 : 700;
    const float launch[] = {1.f,.96f,.9f,.93f,.74f,.79f,.76f,.67f,.59f,.54f,.71f};
    return {base, launch[type], type == SUV || type == Truck ? .42f : .32f};
}

struct Mesh {
    RpAtomic* atomic;
    RpGeometry* original;
};
struct WheelBuffer {
    RpGeometry* source = nullptr;
    RpGeometry* copy = nullptr;
    void clear()
    {
        if(copy) copy->destroy();
        if(source) source->destroy();
        source = copy = nullptr;
    }
};
struct State {
    Tune tune{};
    Class type = Off;
    bool initialized = false;
    Tyre tyres[4]{};
    WheelBuffer wheels[6]{};
    uint32 sparkTick = 0;
    bool broken[4]{};
    CVector cap = CVector(0,0,0);
    float heat = 0, fuel = 0, coast = 0, kick = 0, shift = 0;
    float lastGas = 0, spin = 0;
    bool burnout = false, lifted = false, holdDoor = false;
    int gear = -1, slippingSide = 0;
    unsigned lastImpact = 0, effectTick = 0;
    CPed* escape = nullptr;
    CVector landing = CVector(0,0,0);
    CVector escapeStart = CVector(0,0,0);
    Starter starter;
    bool stalled = false, retry = false, failed = false;
    int cue = -1;
    uint32 cueTime = 0, crashTime = 0;
    float impact = 0, lastCrash = 0;
    void play(VehicleAudio::Voice sound, uint32 now)
    {
        cue = sound;
        cueTime = now;
    }
    std::vector<Mesh> meshes;
};
static std::unordered_map<CEntity*,State> cars;
static State& Track(CVehicle& car)
{
    auto& state = cars[&car];
    if(!state.initialized) {
        state.tune = Tuning(car, state.type);
        state.initialized = true;
    }
    return state;
}
static bool Active(CVehicle& car)
{
    return CollectionFeatures::VehicleDynamicsEnabled() && car.IsCar() && car.pHandling &&
        (!Config().local || (car.pDriver && car.pDriver == FindPlayerPed())) && Track(car).type != Off;
}
static void Release(CVehicle& car, State& state)
{
    if((state.starter.duration || state.stalled) &&
       car.pDriver && car.GetStatus() != STATUS_WRECKED && car.m_fHealth >= 250.f)
        car.bEngineOn = true;
    state.starter.duration = 0;
    state.stalled = state.retry = state.failed = false;
    state.cue = -1;
}
void Reset(CEntity* entity)
{
    auto it = cars.find(entity);
    if(it == cars.end()) return;
    Release(*static_cast<CVehicle*>(entity), it->second);
    for(auto& wheel : it->second.wheels) wheel.clear();
    for(auto& mesh : it->second.meshes) {
        mesh.atomic->setGeometry(mesh.original, 0);
        mesh.original->destroy();
    }
    cars.erase(it);
}
void Toggle(bool enabled)
{
    CollectionFeatures::VehicleDynamicsEnabled() = enabled;
    if(!enabled) while(!cars.empty()) Reset(cars.begin()->first);
}

static float Draw() { return (CGeneral::GetRandomNumber() % 10001) / 10000.f; }
void Enter(CVehicle* car)
{
    if(!CollectionFeatures::VehicleDynamicsEnabled() || !car->IsCar() || car->bEngineOn ||
       !car->pHandling || !Config().crank) return;
    auto& s = Track(*car);
    if(!s.tune.crankMs) return;
    s.retry = s.failed = s.stalled = false;
    float first = Draw(), second = Draw();
    s.starter = {CTimer::GetTimeInMilliseconds(), Delay(s.tune.crankMs, car->m_fHealth, first, second)};
    s.play(VehicleAudio::Relay,s.starter.began);
}
void Leave(CVehicle* car)
{
    auto it = cars.find(car);
    if(it == cars.end()) return;
    auto& s = it->second;
    if(s.starter.duration || s.stalled) car->bEngineOn = false;
    s.starter = {};
    s.stalled = s.retry = s.failed = false;
    s.cue = -1;
    it->second.coast = 0;
    it->second.escape = nullptr;
    it->second.holdDoor = false;
}
static void Control(CAutomobile& car, bool burnout)
{
    if(!CollectionFeatures::VehicleDynamicsEnabled() || car.GetStatus() != STATUS_PLAYER ||
       car.pDriver != FindPlayerPed()) return;
    auto& s = Track(car);
    if(!s.tune.crankMs) return;
    const uint32 now = CTimer::GetTimeInMilliseconds();
    const bool dead = car.m_fHealth < 250.f;
    const bool pressed = CPad::GetPad(0)->GetAccelerate() > 25;
    if(dead && Config().stalls && !s.stalled && !s.starter.duration && car.bEngineOn) {
        s.play(VehicleAudio::Cut,now);
        s.stalled = true;
    }
    if(s.stalled && !s.starter.duration) {
        if(!pressed) s.retry = true;
        else if(s.retry) {
            s.retry = false;
            if(dead) s.play(VehicleAudio::Click,now);
            else {
                s.starter = {now, 1300u + unsigned(700.f * Draw())};
                s.play(VehicleAudio::Relay,now);
            }
        }
    }
    if(s.starter.duration && !s.starter.running(now)) {
        // One missed catch near the fire threshold. A serviceable engine
        // always catches on the next deliberate attempt.
        if(dead || (car.m_fHealth < 350.f && !s.failed)) {
            s.stalled = s.failed = true;
            s.retry = !pressed;
            s.starter.duration = 0;
            s.play(VehicleAudio::Cut,now);
        } else {
            Release(car,s);
            s.play(VehicleAudio::Catch,now);
        }
    }
    if(s.stalled || s.starter.duration) {
        car.bEngineOn = false;
        car.m_fGasPedal = 0.f;
        s.burnout = false;
        return;
    }
    const bool launch = Config().launch;
    if(launch && !burnout && car.m_fGasPedal > 0.f && !car.bIsHandbrakeOn)
        car.m_fGasPedal *= Launch(s.tune.launch, Abs(DotProduct(car.GetForward(),car.m_vecMoveSpeed)));
}

// Work in the live part's local frame. Both variants of a damaged door
// must lose their pane, even when one atomic is currently invisible.
enum Pane { Body, Front, Left, Right, LeftRear, RightRear, Rear };
static Pane Part(CAutomobile& car, RpAtomic* atomic)
{
    for(auto f = RpAtomicGetFrame(atomic); f && RwFrameGetParent(f); f = RwFrameGetParent(f)) {
        if(f == car.m_aCarNodes[CAR_WINDSCREEN]) return Front;
        if(f == car.m_aCarNodes[CAR_DOOR_LF]) return Left;
        if(f == car.m_aCarNodes[CAR_DOOR_RF]) return Right;
        if(f == car.m_aCarNodes[CAR_DOOR_LR]) return LeftRear;
        if(f == car.m_aCarNodes[CAR_DOOR_RR]) return RightRear;
    }
    return Body;
}
static bool Glazing(RpMaterial* mat)
{
    const auto alpha = RpMaterialGetColor(mat)->alpha;
    if(!alpha || alpha == 255) return false;
    auto tex = RpMaterialGetTexture(mat);
    if(!tex) return true;
    const char* name = RwTextureGetName(tex);
    // Stock III marks paintable glass as @hite. Damaged window and
    // dent textures both use alpha 250, but only glass uses white128.
    return !*name || !_stricmp(name,"@hite") || !_stricmp(name,"white128") ||
        (!_stricmp(name,"white") && alpha < 240) || strstr(name,"glass") || strstr(name,"shatt") || strstr(name,"window");
}
static bool Eligible(RpGeometry* g)
{
    return g && g->meshHeader && !(g->flags & rw::Geometry::NATIVE) && g->numMorphTargets == 1 &&
        g->numVertices > 0 && g->numVertices <= 20000 && g->morphTargets[0].vertices && !RpSkinGeometryGetSkin(g);
}
struct Trace {
    CAutomobile& car;
    CVector origin, delta;
    float best = 1.00001f;
    Pane hit = Body;
};

// A panel hit in the coarse COL hull alone must not break a window behind
// the panel. Trace the visible triangle list, including opaque blockers.
static RpAtomic* Intersect(RpAtomic* atomic, void* data)
{
    auto& ray = *static_cast<Trace*>(data);
    auto* g = RpAtomicGetGeometry(atomic);
    if(!(RpAtomicGetFlags(atomic) & rpATOMICRENDER) || !Eligible(g)) return atomic;
    auto* frame = RpAtomicGetFrame(atomic);
    const char* name = GetFrameNodeName(frame);
    if(name && (strstr(name,"vlo") || strstr(name,"_lo"))) return atomic;
    const auto part = Part(ray.car, atomic);
    auto fromWorld = Invert(CMatrix(RwFrameGetLTM(frame)));
    const CVector origin = fromWorld * ray.origin;
    const CVector delta = Multiply3x3(fromWorld, ray.delta);
    auto* v = g->morphTargets[0].vertices;
    auto* header = g->meshHeader;
    const bool strip = header->flags & rw::MeshHeader::TRISTRIP;
    for(int i=0; i<header->numMeshes; ++i) {
        auto& m = header->getMeshes()[i];
        if(!m.indices || !m.material) continue;
        for(unsigned j=2; j<m.numIndices; j+=strip ? 1 : 3) {
            const auto* idx = m.indices + j - 2;
            if(idx[0]>=g->numVertices || idx[1]>=g->numVertices || idx[2]>=g->numVertices) continue;
            const CVector a = v[idx[0]], ab = CVector(v[idx[1]]) - a, ac = CVector(v[idx[2]]) - a;
            const auto p = CrossProduct(delta, ac);
            const float det = DotProduct(ab,p);
            if(Abs(det) < .000001f) continue;
            const auto diff = origin - a;
            float u = DotProduct(diff,p) / det;
            if(u < 0.f || u > 1.f) continue;
            const auto q = CrossProduct(diff, ab);
            float w = DotProduct(delta,q) / det;
            if(w < 0.f || u+w > 1.f) continue;
            float t = DotProduct(ac,q) / det;
            if(t < 0.f || t >= ray.best) continue;
            ray.best = t;
            ray.hit = Body;
            if(part == Front) ray.hit = Front;
            else if(Glazing(m.material)) {
                if(part != Body) ray.hit = part;
                else {
                    auto local = Invert(ray.car.GetMatrix()) * (ray.origin + ray.delta*t);
                    if(local.y < -.35f && local.z > .05f) ray.hit = Rear;
                }
            }
        }
    }
    return atomic;
}

struct Break {
    CAutomobile& car;
    Pane pane;
    bool changed = false;
    CVector centre = CVector(0,0,0);
};
static RpAtomic* RemovePane(RpAtomic* atomic, void* data)
{
    auto& hit = *static_cast<Break*>(data);
    auto part = Part(hit.car,atomic);
    if(part != (hit.pane == Rear ? Body : hit.pane)) return atomic;
    auto* g = RpAtomicGetGeometry(atomic);
    if(!Eligible(g)) return atomic;
    auto* header = g->meshHeader;
    auto* points = g->morphTargets[0].vertices;
    const auto world = CMatrix(RwFrameGetLTM(RpAtomicGetFrame(atomic)));
    const auto local = Invert(hit.car.GetMatrix()) * world;
    RpGeometry* copy = nullptr;
    for(int i=0; i<header->numMeshes; ++i) {
        auto& m = header->getMeshes()[i];
        if(!m.material || !Glazing(m.material) || !m.indices || m.numIndices < 3) continue;
        CVector centre(0,0,0);
        bool valid = true, solid = false;
        for(unsigned j=0; j<m.numIndices; ++j) {
            if(m.indices[j] >= g->numVertices) { valid = false; break; }
            CVector v = points[m.indices[j]];
            if(hit.pane == Rear && (local*v).y > -.20f) { valid = false; break; }
            centre += v;
            solid |= m.indices[j] != m.indices[0];
        }
        if(!valid || !solid) continue;
        if(!copy) copy = Re3CopyVehicleGeometry(g);
        if(!copy) return atomic;
        // Collapse just this mesh. Strip order, UVs and shared material
        // references remain intact. Never edit the model's own buffers.
        auto& mesh = copy->meshHeader->getMeshes()[i];
        for(unsigned j=1; j<mesh.numIndices; ++j) mesh.indices[j] = mesh.indices[0];
        hit.centre = world * (centre / float(m.numIndices));
    }
    if(copy) {
        auto& meshes = Track(hit.car).meshes;
        bool saved = false;
        for(auto& m : meshes) if(m.atomic == atomic) saved = true;
        if(!saved) {
            meshes.push_back({atomic,g});
            g->addRef();
        }
        atomic->setGeometry(copy,0);
        copy->destroy();
        hit.changed = true;
    }
    return atomic;
}
// Some III cars have a visible windscreen but no pair of SURFACE_GLASS
// collision triangles. Measure the live mesh before the panel disappears.
static bool FrontDebris(CAutomobile& car)
{
    if(!GlassEnabled() || !car.m_rwObject || !Active(car)) return false;
    struct Bounds {
        CAutomobile& car;
        CVector lo = CVector(100,100,100), hi = CVector(-100,-100,-100);
    } bounds{car};
    RpClumpForAllAtomics(car.GetClump(), [](RpAtomic* a, void* context) -> RpAtomic* {
        auto& b = *static_cast<Bounds*>(context);
        auto* g = RpAtomicGetGeometry(a);
        if(Part(b.car,a) != Front || !Eligible(g) || !(RpAtomicGetFlags(a) & rpATOMICRENDER)) return a;
        const auto local = Invert(b.car.GetMatrix()) * CMatrix(RwFrameGetLTM(RpAtomicGetFrame(a)));
        for(int i=0; i<g->numVertices; ++i) {
            CVector v = local * CVector(g->morphTargets[0].vertices[i]);
            b.lo.x = Min(b.lo.x,v.x); b.hi.x = Max(b.hi.x,v.x);
            b.lo.y = Min(b.lo.y,v.y); b.hi.y = Max(b.hi.y,v.y);
            b.lo.z = Min(b.lo.z,v.z); b.hi.z = Max(b.hi.z,v.z);
        }
        return a;
    }, &bounds);
    const auto span = bounds.hi - bounds.lo;
    if(span.x < .1f || span.z < .05f || span.x > 5.f || span.y > 4.f || span.z > 3.f) return false;
    const auto centre = car.GetMatrix() * ((bounds.lo + bounds.hi)*.5f);
    const auto up = car.GetUp()*span.z - car.GetForward()*span.y;
    const auto right = car.GetRight()*(span.x*.92f);
    const auto velocity = car.m_vecMoveSpeed + car.GetUp()*.085f + car.GetForward()*.065f;
    // Type zero starts immediately, including when a pooled shard is reused.
    CGlass::GeneratePanesForWindow(0, centre - (right+up)*.5f, up, right, velocity,
        centre, .079f, false, false, 2, true);
    DMAudio.PlayOneShot(car.m_audioEntityId, SOUND_CAR_WINDSHIELD_CRACK, 0.f);
    return true;
}

static bool Shatter(CAutomobile& car, Pane pane)
{
    if(pane == Body || !car.m_rwObject) return false;
    if(pane == Front) {
        if(!car.m_aCarNodes[CAR_WINDSCREEN]) return false;
        const int status = car.Damage.GetPanelStatus(VEHPANEL_WINDSCREEN);
        if(status == PANEL_STATUS_MISSING) return false;
        car.Damage.SetPanelStatus(VEHPANEL_WINDSCREEN,
            status == PANEL_STATUS_OK ? PANEL_STATUS_SMASHED1 : PANEL_STATUS_MISSING);
        car.SetPanelDamage(CAR_WINDSCREEN, VEHPANEL_WINDSCREEN, true);
        return true;
    }
    Break hit{car,pane};
    RpClumpForAllAtomics(car.GetClump(),RemovePane,&hit);
    if(!hit.changed) return false;
    const auto right = pane == Rear ? car.GetRight()*1.08f : car.GetForward()*.65f;
    const auto up = car.GetUp()*.39f;
    CGlass::GeneratePanesForWindow(0, hit.centre - (right+up)*.5f, up, right,
        car.m_vecMoveSpeed, hit.centre, .06f, false, false, 2, true);
    DMAudio.PlayOneShot(car.m_audioEntityId, SOUND_CAR_WINDSHIELD_CRACK, 0.f);
    return true;
}
bool HandlesGlass(CEntity* entity)
{
    if(!GlassEnabled() || !entity || !entity->IsVehicle() || !static_cast<CVehicle*>(entity)->IsCar()) return false;
    auto& car = *static_cast<CAutomobile*>(entity);
    return car.m_rwObject && Active(car);
}
bool Shot(CEntity* entity, const CVector& origin, const CVector& target)
{
    if(!HandlesGlass(entity)) return false;
    auto& car = *static_cast<CAutomobile*>(entity);
    if(car.bBulletProof || !car.bCanBeDamaged) return false;
    Trace ray{car,origin,target-origin};
    RpClumpForAllAtomics(car.GetClump(),Intersect,&ray);
    return Shatter(car,ray.hit);
}

#include "VehicleMotion.inc"
#include "VehiclePanels.inc"
#include "VehicleMix.inc"

static void Impact(CAutomobile& car, int piece, float impulse, float multiplier)
{
    if(!Active(car) || multiplier != 1.f ||
       !Severe(impulse,car.m_fMass,.16f)) return;
    auto& state = Track(car);
    if(!state.tune.crankMs) return;
    Crash(car,state,piece,impulse);
    if(GlassEnabled()) {
        switch(piece) {
        case CAR_PIECE_DOOR_LF: Shatter(car,Left); break;
        case CAR_PIECE_DOOR_RF: Shatter(car,Right); break;
        case CAR_PIECE_DOOR_LR: Shatter(car,LeftRear); break;
        case CAR_PIECE_DOOR_RR: Shatter(car,RightRear); break;
        case CAR_PIECE_BUMP_REAR: Shatter(car,Rear); break;
        }
    }
    const bool stalls = Config().stalls;
    if(stalls && car.GetStatus() == STATUS_PLAYER && car.pDriver == FindPlayerPed() &&
       car.bEngineOn && car.m_fHealth > 250.f && !state.starter.duration &&
       Severe(impulse,car.m_fMass,state.tune.stall) &&
       (car.m_fHealth < 600.f || (Severe(impulse,car.m_fMass,.6f) && Draw() < .35f))) {
        state.stalled = true;
        state.retry = false;
        state.play(VehicleAudio::Cut,CTimer::GetTimeInMilliseconds());
        car.bEngineOn = false;
        car.m_fGasPedal = 0.f;
    }
}
}
