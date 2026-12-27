#pragma once
void Re3PixelSuspend(bool suspended);
class CVector;
extern bool Re3PixelNativeFixture;
struct Re3PixelFixtureScope {
    bool previous;
    Re3PixelFixtureScope():previous(Re3PixelNativeFixture){Re3PixelNativeFixture=true;}
    ~Re3PixelFixtureScope(){Re3PixelNativeFixture=previous;}
};
class CEntity;
void Re3PixelFixtureLight(CEntity*,int,const CVector&,float,float,float,float);
void Re3PixelHostInit();
void Re3PixelBeginWorld();
bool Re3PixelFog();
bool Re3PixelRain();
#ifdef RW_D3D11
inline int Re3PixelParticleKind(int){return 0;}
#else
int Re3PixelParticleKind(int type);
#endif
#ifdef RW_D3D11
void Re3PixelAtmosphere(bool lightning);
void Re3PixelD3D11EndWorldProjection();
void Re3PixelD3D11CommitFrameLights();
bool Re3PixelD3D11SubmitWorld();
#include <cstdint>
namespace rw::d3d11 { struct BuildingInstance; struct BuildingRun; }
void Re3PixelD3D11CaptureBuilding(CEntity*, std::uint64_t publication, rw::d3d11::BuildingInstance&);
void Re3PixelD3D11RequireNativeActorLights();
void Re3PixelD3D11CommitActorLights();
void Re3PixelD3D11SubmitWorldEntity(CEntity*, const rw::d3d11::BuildingInstance* = nullptr);
bool Re3PixelD3D11SubmitBuildingRun(const rw::d3d11::BuildingInstance&, const rw::d3d11::BuildingRun&);
namespace rw { struct Atomic; struct Clump; }
bool Re3PixelD3D11PublishAtomic(rw::Atomic*);
bool Re3PixelD3D11SubmitVehicleParts(CEntity*,rw::Clump*);
bool Re3PixelD3D11SubmitVehicle(CEntity*);
bool Re3PixelD3D11SubmitPed(CEntity*);
bool Re3PixelD3D11SubmitScenery(std::uint64_t identity);
#include "../../vendor/librw/src/PixelBuildingSurface.h"
using Re3SurfaceEmission = gta2k::pixel::SurfaceEmission;
gta2k::pixel::WindowAppearance Re3PixelD3D11WindowAppearance(int model);
gta2k::pixel::SurfaceFrame Re3PixelD3D11SurfaceFrame();
Re3SurfaceEmission Re3PixelD3D11Surface(CEntity*);
void Re3PixelD3D11SelectSurface(const Re3SurfaceEmission&);
void Re3PixelD3D11DrawAlphaPart(rw::Atomic*);
void Re3PixelD3D11SubmitClump(rw::Clump*);
#endif
void Re3PixelBackground();
bool Re3PixelHideClouds();
bool Re3PixelSkyBodies();
class CVehicle;
void Re3PixelAircraftLights(CVehicle*);
void Re3PixelRenderSkyBodies();
void Re3PixelSolarDirection(CVector&);
void Re3PixelResetLights();
void Re3PixelLight(unsigned char,const CVector&,const CVector&,float,float,float,float);
void Re3PixelRender();
void Re3PixelSurface();
void Re3PixelBeginCoronas();
void Re3PixelEndCoronas();
bool Re3PixelUsesSurface();
#ifdef RW_D3D9
bool Re3PixelAirVelocity(const CVector* position,CVector& velocity);
#endif
class CEntity;
bool Re3PixelReplaceBeam(CEntity*);
bool Re3PixelIsWindowOverlay(CEntity*);
CVector Re3PixelWindowTint(CEntity*);
#ifdef RW_D3D9
namespace rw { struct Texture; }
struct Re3PixelFacadeAtlasScope {
    const bool active;
    explicit Re3PixelFacadeAtlasScope(bool enable);
    ~Re3PixelFacadeAtlasScope();
    Re3PixelFacadeAtlasScope(const Re3PixelFacadeAtlasScope&)=delete;
    Re3PixelFacadeAtlasScope& operator=(const Re3PixelFacadeAtlasScope&)=delete;
};
void Re3PixelFacadeMaterial(const rw::Texture*,CEntity*,float night);
#endif
void Re3PixelSelectWorldEmission(CEntity*);
int Re3PixelWorldModel();
bool Re3PixelSkipLightCard(const char*,int);
void Re3PixelForwardSign(const char*,unsigned char,unsigned char,unsigned char,int);

void Re3PixelWaterColour(unsigned char&,unsigned char&,unsigned char&);
void Re3PixelLitterColour(const CVector&,unsigned char&,unsigned char&,unsigned char&);
