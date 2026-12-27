#pragma once
#include "common.h"
#include "ParticleType.h"
class CParticle;class CVector;class CObject;class CVehicle;struct tParticleSystemData;
void Gta2kAdaptReferenceFire(tParticleSystemData*);
void Gta2kInitReferenceFireRasters(tParticleSystemData*);
void Gta2kShutdownReferenceFireRasters();
int Gta2kReferenceFireRasterCount(const void*);
void Gta2kPrepareReferenceFireParticle(tParticleType,CParticle*);
int Gta2kFireRenderIntensity(tParticleType,int,int);
bool Gta2kReferenceFireProfile(tParticleType);
bool Gta2kReferenceFireSolid(tParticleType);
bool Gta2kReferenceExplosionLightEnabled();
void Gta2kStartReferenceExplosion(unsigned,const CVector&,unsigned);
void Gta2kUpdateReferenceExplosionFlares();
bool Gta2kReferenceFireLight(const CVector&,float,float);
bool Re3PixelFireLight(const CVector&, float strength, const void* emitter);
bool Re3PixelBlast(const CVector&, int type, int remaining);
bool Re3PixelFireParticle(CParticle*, bool vehicle, bool pool, bool bay=false, bool pedestrian=false);
struct Re3EngineOutlet { CVector exit,light; float aperture; bool panel; bool guided=false; CVector smoke=exit; int smokeSlot=-1; };
CParticle* Re3PixelEngineSmoke(CParticle*,const Re3EngineOutlet&);
Re3EngineOutlet Re3PixelEngineOutlet(CVehicle*,const CVector&,bool burning=true);
uint32_t Re3PixelGround(float,float,float,float*);
uint32_t Re3PixelTrace(const float from[3],const float to[3],float result[6]);
float Re3PixelEvaporate(float,float,float,float);
void Re3PixelSlideFlame(CParticle&,CVector&);
void Re3PixelDamageVapour(CVehicle&);
bool Re3PixelSmokeType(int type);
bool Re3PixelDrawClouds();
bool Re3PixelMapMist();
void Re3PixelExhaust(CParticle*,const CVector&,CVehicle&);
void Re3PixelDrawGas();
bool Re3PixelDeferFlame(int type);
void Re3PixelRenderFlames();
void Gta2kReferenceFlameJetLights();
void Gta2kResetReferenceExplosionFlares();
#ifdef RW_D3D11
void Gta2kPublishReferenceExplosionFlares();
#endif
void Gta2kRenderReferenceExplosionFlares();
void Gta2kAttachFlyingPartTrail(CObject*);
void Gta2kDetachFlyingPartTrail(CObject*);
void Gta2kUpdateFlyingPartTrails();
void Gta2kResetFlyingPartTrails();
void Re3FireBeforeReload();
void Re3FireReloadCollectionBanks(void (*reloadTextures)() = nullptr);
void Re3FireAfterReload();
void Gta2kEditionExhaustPosition(CVehicle*,CVector&);
RwTexture* Gta2kEditionParticleTexture(const char*,const char*);
int Re3FireParticleStyle();
bool Re3FireSelectParticleStyle(int);
bool Re3FireDepthSort();

float Re3FireExplosionCoronaSize(unsigned kind,float original);
unsigned Re3FireExplosionCoronaTexture(unsigned original);
void Re3FireWeaponBlast(int type,const CVector&,const RwRGBA&,const RwRGBA&);
void Re3FireVehicleLight(const CVector&);
