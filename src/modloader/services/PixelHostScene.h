#pragma once
#include <cstdint>
#include <memory>

class CEntity;
class CVector;
class CMatrix;

class CVehicle;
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
inline constexpr int StadiumModel = 1952; // clnm_stadium
float NightFixtureIntensity();
void SubmitStadiumFloodlights(CEntity* entity, float night);
void SubmitStadiumFloodlights(const CMatrix& transform, std::uintptr_t corona, float night);
bool UsesAuthoredSun();
CVector FixtureLocalDirection(int model, int effect);
unsigned FacadeSeed(const CVector& position);
}
