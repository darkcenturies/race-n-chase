#pragma once
float Gta2kHorizonClip(float weatherClip);
float Gta2kDetailScanClip(float cameraClip,float nearLodRange=0);
float Gta2kHorizonWaterDistance(float nativeDistance);
float Gta2kHorizonLodDistance(float distance,float modelLimit);
#ifdef RW_D3D11
// Custom callbacks are borrowed only during publication. The built-in
// policy publishes a mode value for the scene worker instead.
struct Re3HorizonLodPolicy {
    void* user;
    float (*sample)(void*, float, float);
    int mode;
};
Re3HorizonLodPolicy Re3HorizonPolicyForPublication();
#endif
int Gta2kHorizonIslandLoading(int original);
void Gta2kHorizonChanged(signed char before,signed char after);
#ifdef GTA2K_SOURCE_TESTING
void Gta2kHorizonProbeReset();
void Gta2kHorizonProbeVisible(float distance,float limit);
unsigned Gta2kHorizonProbeDistant();
#endif
