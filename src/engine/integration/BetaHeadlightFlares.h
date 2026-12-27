#pragma once

// The two front lamps share the optical strength of one bright searchlight.
// Radians are measured from behind the car, so a head-on view is pi.
// Ease out as the native close-lamp cone ends (acos(-0.97) = 2.896).
inline int BetaHeadlightFade(int fade, float angle, float distance, float x, float y)
{
    if (fade <= 0 || angle <= 2.896f || distance <= 1.5f || distance >= 30.f ||
        x <= 0.f || x >= 1.f || y <= 0.f || y >= 1.f)
        return 0;
    auto ease = [](float t) {
        return t >= 1.f ? 1.f : t * t * (3.f - 2.f * t);
    };
    float edge = x < 1.f - x ? x : 1.f - x;
    if (y < edge) edge = y;
    if (1.f - y < edge) edge = 1.f - y;
    return int(0.72f * fade * ease((angle - 2.896f) / 0.145f) *
               ease((distance - 1.5f) / 2.5f) * ease((30.f - distance) / 7.f) *
               ease(edge / 0.07f));
}
