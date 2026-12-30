#pragma once
extern float Gta2kVehicleSpawnScale,Gta2kPedSpawnScale,Gta2kShadowScale;
extern float Gta2kBuildingLodScale,Gta2kVehicleLodScale,Gta2kPedLodScale;
float Gta2kBuildingLodDistance(float nativeDistance);
extern bool Re3NativeBuildingLod;
inline float Re3ModelLodDistance(float value) {
    return Re3NativeBuildingLod ? value : Gta2kBuildingLodDistance(value);
}
float Gta2kVehicleLodDistance(float nativeDistance);
float Gta2kPedLodDistance(float nativeDistance);
float Gta2kVehicleVisibleDistance(float nativeDistance);
float Gta2kPedVisibleDistance(float nativeDistance);
float Gta2kVehicleDistance(float nativeDistance);
float Gta2kPedDistance(float nativeDistance);
float Gta2kShadowDistance(float nativeDistance);
void Gta2kDistancesLoad();
void Gta2kDistancesSave();
void Gta2kDistancesChanged(float before,float after);
void Gta2kGraphicsDistancesChanged(float before,float after);
void Gta2kDistanceDefaults(bool graphics);
