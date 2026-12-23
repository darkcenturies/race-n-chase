#pragma once
#include "common.h"
class CVehicleModelInfo;
void Gta2kVehicleMaterials(CVehicleModelInfo* model);
#ifdef GTA2K_SOURCE_TESTING
void Gta2kVehicleMaterialTestingAttach();
void Gta2kVehicleMaterialsBaseline(RpClump* clump,bool original);
#endif
