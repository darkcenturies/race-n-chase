#pragma once
// Standalone display preferences are independent of campaign service state.
struct Re3ViewSettings {
    float vehicleRange = 1.f;
    float pedRange = 1.f;
    signed char fullMapLod = 1;
    void normalize();
};
extern Re3ViewSettings Re3View;
void Re3SpatialSync();
