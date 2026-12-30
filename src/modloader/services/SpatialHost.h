#pragma once
// Standalone display preferences are independent of campaign service state.
struct Re3ViewSettings {
    float vehicleRange = 1.f;
    float pedRange = 1.f;
    signed char fullMapLod = 1;
    bool classic = false;
    void normalize();
    float clampDraw(float value) const;
    float drawPosition(float value) const;
    float stepDraw(float value, int direction, int bars) const;
};
extern Re3ViewSettings Re3View;
void Re3SpatialSync();
