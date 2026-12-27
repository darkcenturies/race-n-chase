#include "RncPlugin.h"

RNC_EXPORT void Fixture(int model, bool cinema, bool traffic, bool vehicle,
                        float& size, float& intensity, bool& blue, bool& warm, bool& billboard)
{
    switch (model) {
    case 880: size = 4.70f; intensity = .91f; billboard = true; break;
    case 1394: size = 2.85f; intensity = cinema ? 0.f : 1.32f; blue = true; break;
    case 1393: case 1345: case 1404: size = 1.87f; intensity = .36f; warm = true; break;
    case 256: size = 1.26f; intensity = .14f; break;
    default:
        if (traffic) { size = 1.78f; intensity = .55f; }
        else if (vehicle) { size = 1.18f; intensity = .26f; }
        else if (model > 0) { size = 1.75f; intensity = .45f; }
    }
}
