// Shared by the two DX9 renderers. Each pool slot owns the spring for its current vehicle.
#include "CollectionFeatures.h"
#include "Collision.h"
#include "Automobile.h"
#include "ModelInfo.h"
#include "Pools.h"
#include <vector>
#include <cmath>

namespace {
struct WhipSettings {
    float length = 1.65f;
    float frequency = 1.35f;
    float damping = 0.21f;

    WhipSettings() {
#ifdef _WIN32
        const wchar_t* path = _wgetenv(L"GTA_COLLECTION_ANTENNA_SETTINGS");
        FILE* file = path ? _wfopen(path, L"r") : nullptr;
#else
        const char* path = getenv("GTA_COLLECTION_ANTENNA_SETTINGS");
        FILE* file = path ? fopen(path, "r") : nullptr;
#endif
        if (!file) return;
        float metres, hz, ratio;
        if (fscanf(file, "%f %f %f", &metres, &hz, &ratio) == 3 &&
            metres >= 0.25f && metres <= 4 && hz >= 0.5f && hz <= 4 && ratio >= 0.1f && ratio <= 1) {
            length = metres; frequency = hz; damping = ratio;
        }
        fclose(file);
    }
};

struct VehicleSpring {
    int ref = -1, model = -1;
    uint32 time = 0;
    CVector local, lastBase, lastSpeed, bend, velocity;
};

CVector WhipMount(CVehicle& car)
{
    CColModel& col = *car.GetColModel();
    const auto& box = col.boundingBox;
    CMatrix identity;
    identity.SetUnity();
    auto surfaceAt = [&](float x, float y, CVector& surface) {
        CColLine ray(CVector(x, y, box.max.z + 0.1f), CVector(x, y, box.min.z - 0.1f));
        CColPoint hit;
        float fraction = 1.0f;
        if (CCollision::ProcessLineOfSight(ray, identity, col, hit, fraction, false
#ifdef COLLECTION_ANTENNAS_VICE
            , false
#endif
        )) {
            surface = hit.point;
            return true;
        }
        return false;
    };
    CVector surface;
    auto* model = static_cast<CVehicleModelInfo*>(CModelInfo::GetModelInfo(car.GetModelIndex()));
    if (car.IsCar() && model->m_vehicleType == VEHICLE_TYPE_CAR) {
        const float width = box.max.x - box.min.x;
        CVector fender(box.max.x - 0.08f * width,
            box.min.y + 0.72f * (box.max.y - box.min.y),
            box.min.z + 0.60f * (box.max.z - box.min.z));
        // Use the rest pose so steering, suspension and damaged wheels cannot move the mount.
        RwFrame* wheel = model->m_clump ? model->GetFrameFromId(model->m_clump, CAR_WHEEL_RF) : nil;
        if (wheel) {
            const RwV3d& hub = *RwMatrixGetPos(RwFrameGetMatrix(wheel));
            fender.x = Min(hub.x, box.max.x - 0.04f * width);
            fender.y = hub.y;
            fender.z = hub.z + 0.5f * model->m_wheelScale;
        }
        if (surfaceAt(fender.x, fender.y, surface) && surface.z >= fender.z)
            return surface;
        return fender;
    }
    float y = box.min.y + 0.42f * (box.max.y - box.min.y);
    for (float across : {0.66f, 0.5f})
        if (surfaceAt(box.min.x + across * (box.max.x - box.min.x), y, surface))
            return surface;
    return CVector((box.max.x + box.min.x) * 0.5f, y, box.max.z);
}

std::vector<VehicleSpring> springs;
std::vector<CAntenna> whips;

void UpdateVehicleWhips()
{
    static const WhipSettings settings;
    auto* pool = CPools::GetVehiclePool();
    if (!pool) { whips.clear(); springs.clear(); return; }
    whips.resize(pool->GetSize());
    springs.resize(whips.size());
    const uint32 now = CTimer::GetTimeInMilliseconds();
    const float omega = 6.2831853f * settings.frequency;
    for (int i = 0; i < pool->GetSize(); ++i) {
        auto& wire = whips[i];
        auto& s = springs[i];
        wire.active = false;
        CVehicle* car = pool->GetSlot(i);
        // CEntity assigns this uniform random seed once, in its constructor.
        if (!car || !(car->m_randomSeed & 0x100) || !car->m_rwObject ||
            !car->bIsVisible || !car->GetIsOnScreen()) { s.ref = -1; continue; }

        const int ref = CPools::GetVehicleRef(car);
        bool reset = s.ref != ref || s.model != car->GetModelIndex();
        if (reset) {
            s.local = WhipMount(*car);
            s.ref = ref;
            s.model = car->GetModelIndex();
        }
        const CVector base = car->GetMatrix() * s.local;
        const CVector up = car->GetUp();
        const CVector speed = car->GetSpeed(base - car->GetPosition()) * 50.0f;
        const uint32 elapsed = now - s.time;
        if (reset || elapsed > 150 || (base - s.lastBase).MagnitudeSqr() > 25) {
            s.bend = s.velocity = CVector(0,0,0);
        } else if (elapsed) {
            // Inertia drives the whip on a brake or turn. Drag holds it back at speed.
            // Substeps keep rebound and damping consistent at different render rates.
            s.velocity -= (speed - s.lastSpeed) * 0.44f;
            CVector target = speed * -0.024f;
            if (target.Magnitude() > settings.length) {
                target.Normalise();
                target *= settings.length;
            }
            const int steps = (elapsed + 7) / 8;
            const float dt = elapsed * 0.001f / steps;
            for (int step = 0; step < steps; ++step) {
                s.velocity += ((target - s.bend) * (omega * omega) -
                    s.velocity * (2 * settings.damping * omega)) * dt;
                s.bend += s.velocity * dt;
            }
        }
        s.time = now;
        s.lastSpeed = speed;
        s.lastBase = base;
        const CVector sideways = s.bend - up * DotProduct(up, s.bend);
        wire.active = true;
        wire.pos[0] = base;
        for (int j = 1; j <= 5; ++j) {
            float t = (j - 0.5f) / 5.0f;
            CVector direction = up + sideways * (3.0f * t * t / settings.length);
            direction.Normalise();
            wire.pos[j] = wire.pos[j - 1] + direction * (settings.length / 5);
        }
    }
}
}
