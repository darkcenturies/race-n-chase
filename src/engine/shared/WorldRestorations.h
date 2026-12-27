#pragma once
class CObject;
class CVector;
bool Gta2kWorldPickupLocation(int index,CVector& anchor);
void Gta2kWorldPickupsUpdate();
void Gta2kWorldPickupsClear();
void Gta2kWorldPickupsReset();
void Gta2kWorldCameraOwnControl(bool active);
void Gta2kWorldCameraYield();
void Gta2kWorldCameraCollected(CObject* object);
#ifdef GTA2K_SOURCE_TESTING
void Gta2kWorldPickupsProbe();
#endif
