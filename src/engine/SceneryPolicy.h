#pragma once

// Distance tests are independent of frame rate. A reversing camera has to
// cross a small overlap band before changing the displayed geometry again.
namespace SceneryPolicy {
enum Stage { Detail, Middle, Distant };
inline Stage select(float distance, float nativeRange, float extension, Stage previous) {
    const float span = extension - nativeRange;
    if (span <= 0.f) return Detail;
    const float width = span < 160.f ? span * .4f : 64.f;
    const float start = nativeRange + width * .25f;
    const float end = nativeRange + width;
    const float overlap = width * .10f;
    if (distance < start + (previous == Detail ? overlap : -overlap)) return Detail;
    if (distance < end + (previous == Distant ? -overlap : overlap)) return Middle;
    return Distant;
}

inline bool activeSoon(int hour, int minute, int start) {
    return minute >= 57 && (hour + 1) % 24 == start;
}

// A road and the terrain shell containing it fade around different origins.
// Allow 105 units at street edges, or 190 where a coastal tile spans
// multiple shells. Keep the offset in world units as draw distance changes.
inline float surfaceRange(float nativeRange, float sectorRange, bool coastal) {
    if (nativeRange >= sectorRange) return nativeRange;
    const float end = nativeRange + (coastal ? 190.f : 105.f);
    return end < sectorRange ? end : sectorRange;
}

inline int budget(bool jump, int queued) {
    // Movement requests share the live queue with normal streaming. Reserve
    // a texture slot for every new model. A full scene drains synchronously.
    if (jump) return 160;
    if (queued >= 9) return 0;
    return queued < 3 ? 4 : (10 - queued) / 2;
}

inline float reach(float distance, bool light, float radius) {
    // Long bridge deck meshes can straddle the camera's sector while
    // their origin is already in the next block.
    if (radius > 110.f) radius = 110.f;
    float result = distance + (light ? 90.f : 55.f) + radius;
    return result < 520.f ? result : 520.f;
}
}
