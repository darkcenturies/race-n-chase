#pragma once
#include "CollectionFeatures.h"

// The original parked generator is serialized verbatim in old and new games.
// Temporarily resolve its position against the active map during Process only.
namespace BetaHospital {
inline bool active() {
    return CollectionFeatures::BetaStory() && CollectionFeatures::Component("beta-fulger-portland", false);
}

template<class Point>
class Parking {
    Point& pos;
    float& heading;
    bool moved;
public:
    Parking(Point& p, float& angle, bool available) : pos(p), heading(angle),
        moved(available && p.x == 1140.6875f && p.y == -630.1875f && p.z == -100.f &&
              angle == 0.f && active()) {
        if (moved) {
            pos.x = 1156.f;
            pos.y = -604.f;
            heading = 90.f;
        }
    }
    ~Parking() {
        if (moved) {
            pos.x = 1140.6875f;
            pos.y = -630.1875f;
            heading = 0.f;
        }
    }
};

// HEALTH sends its own medic to the driver's door before leaving for the road.
// Keep their route clear of the player's restart and the courtyard wall.
template<class Point>
void Ambulance(const char* mission, Point& p) {
    if (p.x == 1140.1875f && p.y == -621.5f && p.z == 14.75f &&
        !std::strncmp(mission,"health",8) && active())
        p = Point(1152.f, -588.5f, -100.f);
}
template<class Point>
void Medic(const char* mission, Point& p) {
    if (p.x == 1136.75f && p.y == -617.75f && p.z == 14.6875f &&
        !std::strncmp(mission,"health",8) && active())
        p = Point(1149.5f, -591.f, 14.0625f);
}
}
