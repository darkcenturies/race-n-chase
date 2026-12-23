#pragma once
// Separate ambient populations at native and extended ranges. Native spawn,
// mission, collision and wanted rules continue to choose and validate entities.
float Gta2kPedNativeMultiplier();
bool Gta2kVehiclePopulationAllowed(float nativeTarget,bool extended);
int Gta2kVehicleAmbientCount();
int Gta2kVehicleDispatchCount();
bool Gta2kPedPopulationAllowed(float nativeTarget,bool extended);
void Gta2kGenerateDistantPeds(float nativeMultiplier);
#ifdef GTA2K_SOURCE_TESTING
inline unsigned Gta2kPopulationVehicleTrace[2][1024]{};
#define GTA2K_POP_TRACE(extended,line) (++Gta2kPopulationVehicleTrace[extended?1:0][line])
#else
#define GTA2K_POP_TRACE(extended,line) ((void)0)
#endif
