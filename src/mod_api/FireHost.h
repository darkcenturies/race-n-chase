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
