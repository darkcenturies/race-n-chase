#pragma once
#include <array>
// Frozen world selection scopes these to the locally imported GTA3D world.
bool Gta2kGta3dParticles();
bool Gta2kGta3dVehicleSound(int model, std::array<int,7>& values);
unsigned Gta2kGta3dVehicleSoundCount();
unsigned Gta2kGta3dParticleSkip(unsigned kind,unsigned original);
unsigned Gta2kGta3dParticleCycles(unsigned kind,unsigned original);
bool Gta2kGta3dBoatPropellerSplash();
