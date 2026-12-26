#pragma once

class Re3WaterSurfaceScope {
    bool active = false;
    RwUInt32 sourceBlend = 0, destinationBlend = 0, vertexAlpha = 0;
public:
    Re3WaterSurfaceScope(const RwRGBA& tint, float flatOffset);
    ~Re3WaterSurfaceScope();
    Re3WaterSurfaceScope(const Re3WaterSurfaceScope&) = delete;
    Re3WaterSurfaceScope& operator=(const Re3WaterSurfaceScope&) = delete;
    void End();
};

bool Re3WaterPrepareSurface();
bool Re3WaterBuoyancyLevel(float x, float y, float z, float* level, bool touching);
float Re3WaterWaveDrawDistance(float original);
void Re3WaterCaptureEnvironment();
void Re3WaterCaptureSky();
bool Re3WaterDrawGrid(const RwRGBA* colours, float x, float y, float z);
void Re3WaterShutdown();
#ifdef RW_D3D9
void* Re3WaterVehicleReflection(float level,float relativeVP[16]);
#endif

#ifdef RW_D3D11
#include <memory>
namespace rw::d3d11 { struct WaterGridTile; struct WaterTileSubmission; }
bool Re3WaterCapturePublishedEnvironment();
void Re3WaterCaptureGrid(rw::d3d11::WaterGridTile&, const RwRGBA* colours, float x, float y, float z);
void Re3WaterSubmitTiles(std::shared_ptr<const rw::d3d11::WaterTileSubmission>);
#endif
