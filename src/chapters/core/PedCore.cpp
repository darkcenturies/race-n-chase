#include "PedCore.h"
#include "CoreTrace.h"
#include <cmath>

namespace {
constexpr float pi = 3.14159265358979323846f;

float nearestHeading(float current, float target) {
    if (current + pi < target) target -= 2 * pi;
    else if (current - pi > target) target += 2 * pi;
    return target;
}

float positiveAngle(float angle) {
    if (angle < 0) return angle + 2 * pi;
    if (angle > 2 * pi) return angle - 2 * pi;
    return angle;
}
}

extern "C" float RncPedHeadingDelta(float current, float target) {
    RncCoreHit(17);
    return nearestHeading(current, target) - current;
}

extern "C" int RncPedSteer(float* current, float delta, float limit, float inRangeFraction) {
    RncCoreHit(17);
    if (delta > limit) {
        *current += limit;
        return 1;
    }
    if (delta < -limit) {
        *current -= limit;
        return -1;
    }
    *current += delta * inRangeFraction;
    return 0;
}

extern "C" int RncPedFace(float* current, float* desired, float tolerance, float response) {
    RncCoreHit(17);
    *desired = nearestHeading(*current, *desired);
    const float turn = *current - *desired;
    if (std::fabs(turn) > tolerance) {
        *current -= turn * response;
        return 0;
    }
    return 1;
}

extern "C" int RncPedInView(float bearing, float heading, float halfAngle) {
    RncCoreHit(17);
    const float angle = std::fabs(positiveAngle(bearing) - positiveAngle(heading));
    return angle < halfAngle || angle > 2 * pi - halfAngle;
}

extern "C" int RncPedSight(float forwardDot, float distance, float range, int targeting) {
    RncCoreHit(17);
    return targeting || (forwardDot >= 0 && distance < range);
}

extern "C" int RncPedTargetSide(float delta, int left, int allowZeroRight, float rejected, float* best) {
    RncCoreHit(17);
    const bool match = left ? delta > 0 : (delta < 0 || (allowZeroRight && delta == 0));
    const float score = match ? -std::fabs(delta) : rejected;
    if (!(score > *best)) return 0;
    *best = score;
    return 1;
}

extern "C" int RncPedWanderLink(float x, float y, float forwardX, float forwardY, float* best) {
    RncCoreHit(17);
    const float score = x * forwardX + y * forwardY;
    if (!(score >= *best)) return -1;
    *best = score;
    // Clockwise octants from north. Boundary slopes belong to diagonals.
    const float width = std::fabs(x);
    if (width > 2 * std::fabs(y)) return x < 0 ? 6 : 2;
    if (y > 2 * width) return 0;
    if (y < -2 * width) return 4;
    if (x < 0) return y > 0 ? 7 : 5;
    return y > 0 ? 1 : 3;
}

extern "C" int RncPedWalkTask(int reverse, int valid, int obey, int fallbackReverse,
                              void* state, RncPedRoadQuery query) {
    RncCoreHit(17);
    if (reverse) return RNC_PED_REVERSE;
    if (!valid) return RNC_PED_RETRY;
    if (obey && query(state, 1)) return RNC_PED_SIGNAL;
    if (obey && query(state, 0)) return RNC_PED_CROSS;
    return fallbackReverse ? RNC_PED_REVERSE : RNC_PED_WALK;
}

extern "C" int RncPedArrived(float distance, float radius, int defer, int heightOk,
                             int requireOvershoot, int overshot, int projected) {
    RncCoreHit(17);
    if (defer) return 0;
    if (distance < radius && heightOk && (!requireOvershoot || overshot)) return 1;
    return !requireOvershoot && projected;
}

extern "C" int RncPedBlocker(int count, float* limit, int inclusive, void* state, RncPedObstacleQuery probe) {
    RncCoreHit(17);
    int selected = -1;
    for (int i = 0; i < count; ++i) {
        float distance;
        if (!probe(state, i, &distance)) continue;
        if (distance < *limit || (selected < 0 && inclusive && distance == *limit)) {
            *limit = distance;
            selected = i;
        }
    }
    return selected;
}

extern "C" int RncPedFollow(float distance, float stop, float catchUp, int inclusive,
                            int standing, int clear, int separated) {
    RncCoreHit(17);
    if (!standing && (distance < stop || (inclusive && distance == stop)))
        return clear ? RNC_PED_CLOSE : RNC_PED_PAUSE;
    if (separated || distance > catchUp || (inclusive && distance == catchUp))
        return RNC_PED_CATCH_UP;
    return RNC_PED_TRACK;
}

extern "C" int RncPedTravel(int aboard, int wantsRide, int sameVehicle, int canBoard, int canLeave) {
    RncCoreHit(17);
    if (aboard) {
        if (wantsRide && sameVehicle) return RNC_PED_RIDE;
        return canLeave ? RNC_PED_LEAVE : RNC_PED_WAIT;
    }
    if (!wantsRide) return RNC_PED_ON_FOOT;
    return canBoard ? RNC_PED_BOARD : RNC_PED_WAIT;
}

extern "C" int RncPedDriverDoor(float leftSquared, float rightSquared, int preferLeft,
                                void* state, RncPedDoorCheck check) {
    RncCoreHit(17);
    if (preferLeft || leftSquared < rightSquared) {
        if (check(state, RNC_PED_LEFT_CLEAR)) return RNC_PED_LEFT;
        return check(state, RNC_PED_RIGHT_CLEAR) ? RNC_PED_RIGHT : RNC_PED_NO_DOOR;
    }
    if (!check(state, RNC_PED_RIGHT_CLEAR))
        return check(state, RNC_PED_LEFT_CLEAR) ? RNC_PED_LEFT : RNC_PED_NO_DOOR;
    // Keep the native short-circuit order, including the second clearance
    // query when the passenger is protected and the door is also reserved.
    if ((check(state, RNC_PED_PROTECTED_PASSENGER) && check(state, RNC_PED_LEFT_CLEAR)) ||
        (check(state, RNC_PED_RIGHT_RESERVED) && check(state, RNC_PED_LEFT_CLEAR)))
        return RNC_PED_LEFT;
    return RNC_PED_RIGHT;
}

extern "C" int RncPedPassengerDoor(const float* distancesSquared, int count) {
    RncCoreHit(17);
    if (count <= 0) return RNC_PED_NO_DOOR;
    int nearest = 0;
    for (int i = 1; i < count; ++i)
        if (distancesSquared[i] < distancesSquared[nearest]) nearest = i;
    return nearest;
}

extern "C" int RncPedAlternateExit(const RncPedDoor* doors, int count, int current, unsigned reserved,
                                   int ignoreSeats, int canCrossOccupied, int unknown) {
    RncCoreHit(17);
    for (int i = 0; i < count; ++i) {
        if (doors[i].id != current || (i ^ 1) >= count) continue;
        const auto& other = doors[i ^ 1];
        if (!ignoreSeats && (other.occupied || (reserved & other.mask)) &&
            !(other.occupied && canCrossOccupied))
            return RNC_PED_NO_DOOR;
        return other.id;
    }
    return unknown;
}

extern "C" int RncPedEscape(int changed, int expired, int unsafeAtExpiry, int clearedBoth) {
    RncCoreHit(17);
    if (changed) return RNC_PED_REPLAN;
    if (expired) return unsafeAtExpiry ? RNC_PED_EXTEND : RNC_PED_FINISH;
    return clearedBoth ? RNC_PED_FINISH : RNC_PED_CONTINUE;
}

extern "C" int RncPedThreat(RncPedThreats* scan, float distanceSquared, int visible,
                            int attacking, int targetingSelf, int ranged) {
    RncCoreHit(17);
    if (!visible && (scan->confirmed || !attacking)) return 0;
    if (attacking && targetingSelf) {
        if (!(distanceSquared < scan->attacker * scan->attacker)) return 0;
        scan->attacker = std::sqrt(distanceSquared);
        scan->nearest = scan->attacker;
        if (visible) scan->confirmed = 1;
        else scan->suspected = 1;
        return 1;
    }
    if (visible ? (attacking || scan->confirmed) : (!ranged || scan->suspected)) return 0;
    if (!(distanceSquared < scan->nearest * scan->nearest)) return 0;
    scan->nearest = std::sqrt(distanceSquared);
    if (!visible) scan->suspected = 1;
    return 1;
}

extern "C" int RncPedReact(int highest, int previous, int filter, float light,
                           void* state, RncPedResponse respond) {
    RncCoreHit(17);
    for (int rank = highest; rank >= 0 && rank != previous; --rank) {
        if (filter >= 0 && filter != rank) continue;
        if ((light > 0 || (rank == highest && light != 0)) && respond(state, rank))
            return rank;
    }
    return -1;
}

namespace {
// The midpoint and equal-distance swaps affect which pedestrians survive
// truncation. Recurse only into the smaller partition to bound stack depth.
void order(const RncPedList& ops, void* state, int first, int last) {
    while (first < last) {
        const float pivot = ops.distance(state, first + (last - first) / 2);
        int i = first, j = last;
        while (i <= j) {
            while (ops.distance(state, i) < pivot) ++i;
            while (ops.distance(state, j) > pivot) --j;
            if (i <= j) {
                ops.exchange(state, i, j);
                ++i;
                --j;
            }
        }
        if (j - first < last - i) {
            order(ops, state, first, j);
            first = i;
        } else {
            order(ops, state, i, last);
            last = j;
        }
    }
}
}

extern "C" void RncPedSort(const RncPedList* ops, void* state, int first, int last) {
    RncCoreHit(17);
    if (first >= 0 && first < last) order(*ops, state, first, last);
}

extern "C" int RncPedInsert(float* distances, int count, int capacity, float distance) {
    RncCoreHit(17);
    if (count < 0 || count > capacity) return -1;
    int slot = 0;
    while (slot < count && !(distance < distances[slot])) ++slot;
    if (slot == capacity) return -1;
    for (int i = count < capacity ? count : capacity - 1; i > slot; --i)
        distances[i] = distances[i - 1];
    distances[slot] = distance;
    return slot;
}
