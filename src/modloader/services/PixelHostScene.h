#pragma once
#include <cstdint>
#include <memory>

class CEntity;
class CVector;
class CMatrix;

class CVehicle;
struct AircraftLighting {
    bool pathDriven, measureSpan;
    float propellerRadius;
};
const AircraftLighting* Re3AircraftLighting(int model);
CVector Re3PixelAircraftTip(CVehicle*);

namespace gta2k::pixel {
#ifdef RW_D3D11
struct WorldEnvironment;
struct WorldProjection;
class OccupiedCarDraw {
    bool recording;
public:
    explicit OccupiedCarDraw(bool occupied);
    ~OccupiedCarDraw();
    OccupiedCarDraw(const OccupiedCarDraw&) = delete;
    OccupiedCarDraw& operator=(const OccupiedCarDraw&) = delete;
};
void CaptureWorldEnvironment(std::shared_ptr<WorldEnvironment>&, const WorldProjection&);
void PrepareWorldEnvironment(WorldEnvironment&, const WorldProjection&);
void SelectWorldEnvironment(std::shared_ptr<const WorldEnvironment>);
#endif
bool HasPanelLights(int model);
float NightFixtureIntensity();
void SubmitPanelLights(CEntity* entity, float night);
bool UsesAuthoredSun();
CVector FixtureLocalDirection(int model, int effect);
unsigned FacadeSeed(const CVector& position);
}
