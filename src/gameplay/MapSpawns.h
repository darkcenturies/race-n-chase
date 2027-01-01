#pragma once
#include "CollectionFeatures.h"
#include "MapLocations.h"

namespace MapSpawns {
// A generator belongs to the save. Only its range, blockage and spawn checks
// see the modded transform. Keep the vehicle handle and timers from Process.
template<class Point>
class Parking {
    Point& pos;
    float& heading;
    const Point original;
    const float angle;
    const bool moved;
public:
    Parking(Point& p, float& a, int model, bool available)
        : pos(p), heading(a), original(p), angle(a),
          moved(available && MapLocations::Parking(p, a, model)) {}
    Parking(const Parking&) = delete;
    Parking& operator=(const Parking&) = delete;
    ~Parking() {
        if (moved) {
            pos = original;
            heading = angle;
        }
    }
};

template<class Point>
void Actor(const char* mission, int model, Point& p) {
    MapLocations::Spawn(mission, p, false, model);
}
template<class Point>
void Vehicle(const char* mission, int model, Point& p) {
    MapLocations::Spawn(mission, p, true, model);
}
}
