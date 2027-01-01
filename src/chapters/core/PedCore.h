#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Headings have already been normalized by the native angle routine.
float RncPedHeadingDelta(float current, float target);
// Returns the direction of a rate-limited turn, or zero for an in-range step.
int RncPedSteer(float* current, float delta, float limit, float inRangeFraction);
int RncPedFace(float* current, float* desired, float tolerance, float response);
int RncPedInView(float bearing, float heading, float halfAngle);
// The native caller still traces the ray with its own occlusion flags.
int RncPedSight(float forwardDot, float distance, float range, int targeting);
int RncPedTargetSide(float delta, int left, int allowZeroRight, float rejected, float* best);

// Each native graph filters links and normalizes vectors. Equal scores prefer
// the last eligible link. A negative result leaves the previous choice intact.
int RncPedWanderLink(float x, float y, float forwardX, float forwardY, float* best);

enum RncPedWalkAction {
    RNC_PED_WALK, RNC_PED_REVERSE, RNC_PED_RETRY, RNC_PED_SIGNAL, RNC_PED_CROSS
};
// Query the world lazily. Neither invalid nodes nor a forced reversal may
// reach the graph queries, and a signal takes priority over a plain crossing.
typedef int (*RncPedRoadQuery)(void* state, int signal);
int RncPedWalkTask(int reverse, int valid, int obey, int fallbackReverse,
                   void* state, RncPedRoadQuery query);

// Distance and radius use matching units (linear or squared) supplied by
// the task. Overshoot and projected arrival are independent completion modes.
int RncPedArrived(float distance, float radius, int defer, int heightOk,
                  int requireOvershoot, int overshot, int projected);

typedef int (*RncPedObstacleQuery)(void* state, int index, float* distance);
int RncPedBlocker(int count, float* limit, int inclusive, void* state, RncPedObstacleQuery probe);

enum RncPedFollowAction {
    RNC_PED_TRACK, RNC_PED_PAUSE, RNC_PED_CLOSE, RNC_PED_CATCH_UP
};
// Distances share the caller's metric. A close follower with an obstructed
// view keeps its existing task and must not drop its route history.
int RncPedFollow(float distance, float stop, float catchUp, int inclusive,
                 int standing, int clear, int separated);

enum RncPedTravelAction {
    RNC_PED_WAIT, RNC_PED_ON_FOOT, RNC_PED_BOARD, RNC_PED_RIDE, RNC_PED_LEAVE
};
int RncPedTravel(int aboard, int wantsRide, int sameVehicle, int canBoard, int canLeave);

enum RncPedDoorQuery {
    RNC_PED_LEFT_CLEAR, RNC_PED_RIGHT_CLEAR, RNC_PED_PROTECTED_PASSENGER, RNC_PED_RIGHT_RESERVED
};
enum RncPedDoorChoice { RNC_PED_NO_DOOR = -1, RNC_PED_LEFT, RNC_PED_RIGHT };
typedef int (*RncPedDoorCheck)(void* state, int query);
int RncPedDriverDoor(float leftSquared, float rightSquared, int preferLeft,
                     void* state, RncPedDoorCheck check);
int RncPedPassengerDoor(const float* distancesSquared, int count);

// Adjacent pairs are the two doors of one row. The caller supplies door
// identifiers, reservation flags and any exception for tandem seating.
typedef struct RncPedDoor {
    int id;
    unsigned mask;
    int occupied;
} RncPedDoor;
int RncPedAlternateExit(const RncPedDoor* doors, int count, int current, unsigned reserved,
                        int ignoreSeats, int canCrossOccupied, int unknown);

enum RncPedEscapeAction {
    RNC_PED_CONTINUE, RNC_PED_REPLAN, RNC_PED_EXTEND, RNC_PED_FINISH
};
int RncPedEscape(int changed, int expired, int unsafeAtExpiry, int clearedBoth);

// Keep separate best distances for general threats and direct attackers.
// The native caller owns references, group masks, ray casts and scan cadence.
typedef struct RncPedThreats {
    float nearest, attacker;
    int confirmed, suspected;
} RncPedThreats;
int RncPedThreat(RncPedThreats* scan, float distanceSquared, int visible,
                 int attacking, int targetingSelf, int ranged);

// The callback checks a relationship and attempts the native event. Only an
// accepted response terminates the search. A negative filter means any rank.
typedef int (*RncPedResponse)(void* state, int rank);
int RncPedReact(int highest, int previous, int filter, float light,
                void* state, RncPedResponse respond);

// Keep native object layouts, distance metrics and pointer arrays in the caller.
typedef struct RncPedList {
    float (*distance)(void* state, int index);
    void (*exchange)(void* state, int a, int b);
} RncPedList;
void RncPedSort(const RncPedList* ops, void* state, int first, int last);

// Insert a distance in a bounded nearest-first scan. The caller shifts the
// corresponding entity slots only if the result is nonnegative.
int RncPedInsert(float* distances, int count, int capacity, float distance);

#ifdef __cplusplus
}
#endif
