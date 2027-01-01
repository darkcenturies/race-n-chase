#include "PedCore.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace {
void check(bool ok) { if (!ok) std::abort(); }

struct Candidate { float distance; int id; };
const RncPedList ops = {
    [](void* data, int i) { return static_cast<Candidate*>(data)[i].distance; },
    [](void* data, int i, int j) {
        auto* items = static_cast<Candidate*>(data);
        std::swap(items[i], items[j]);
    }
};

void proximity() {
    Candidate items[] = {{9, 0}, {3, 1}, {1, 2}, {3, 3}, {2, 4}, {0, 5}};
    RncPedSort(&ops, nullptr, 0, -1);
    RncPedSort(&ops, items, 1, 4);
    const int expected[] = {0, 2, 4, 3, 1, 5};
    for (int i = 0; i < 6; ++i) check(items[i].id == expected[i]);
    Candidate tied[] = {{1, 0}, {1, 1}, {1, 2}, {1, 3}};
    RncPedSort(&ops, tied, 0, 3);
    check(tied[0].id == 2 && tied[1].id == 3 && tied[2].id == 0 && tied[3].id == 1);

    // Online scans retain earlier ties, including at the cutoff.
    std::array<float, 4> d{};
    check(RncPedInsert(nullptr, 0, 0, 1) == -1);
    check(RncPedInsert(d.data(), 0, 3, 5) == 0);
    check(RncPedInsert(d.data(), 1, 3, 2) == 0);
    check(RncPedInsert(d.data(), 2, 3, 2) == 1);
    check(RncPedInsert(d.data(), 3, 3, 5) == -1);
    check(RncPedInsert(d.data(), 3, 3, 1) == 0);
    check(RncPedInsert(d.data(), 3, 3, 2) == -1);
    check((d == std::array<float, 4>{1, 2, 2, 0}));
}

void steering() {
    constexpr float pi = 3.14159265358979323846f;
    check(RncPedHeadingDelta(0, pi) == pi);
    check(RncPedHeadingDelta(0, -pi) == -pi);
    check(RncPedHeadingDelta(-pi, pi) == 0);
    for (int i = -32; i <= 32; ++i) {
        for (int j = -32; j <= 32; ++j) {
            const float from = float(i) * pi / 32;
            const float to = float(j) * pi / 32;
            const float delta = RncPedHeadingDelta(from, to);
            check(std::fabs(delta) <= pi + 0.000001f);
            check(std::fabs(std::sin(from + delta) - std::sin(to)) < 0.000001f);
            check(std::fabs(std::cos(from + delta) - std::cos(to)) < 0.000001f);
            for (float limit : {0.0f, 0.25f, pi}) {
                float heading = from;
                const int direction = RncPedSteer(&heading, delta, limit, 1);
                check(heading == from + std::clamp(delta, -limit, limit));
                check(direction == (delta > limit) - (delta < -limit));
            }
        }
    }
    float current = 1;
    check(RncPedSteer(&current, -0.5f, 0.5f, 0.5f) == 0 && current == 0.75f);
    check(RncPedSteer(&current, 1, 0.5f, 0.5f) == 1 && current == 1.25f);
}

void perception() {
    check(RncPedSight(0, 3, 4, false));
    check(!RncPedSight(1, 4, 4, false));
    check(!RncPedSight(-1, 3, 4, false));
    check(RncPedSight(-1, 5, 4, true));
    constexpr float pi = 3.14159265358979323846f;
    for (int i = -40; i <= 40; ++i) {
        for (int j = -40; j <= 40; ++j) {
            const float a = float(i) * pi / 40, b = float(j) * pi / 40;
            const float difference = std::fabs((a < 0 ? a + 2 * pi : a) - (b < 0 ? b + 2 * pi : b));
            for (float angle : {0.0f, 0.25f, pi / 2, pi})
                check(RncPedInView(a, b, angle) == (difference < angle || 2 * pi - angle < difference));
            float desired = b;
            if (a - pi > b) desired += 2 * pi;
            else if (pi + a < b) desired -= 2 * pi;
            float current = a, target = b;
            const bool done = std::fabs(a - desired) <= 0.05f;
            check(RncPedFace(&current, &target, 0.05f, 0.2f) == int(done));
            check(target == desired && current == (done ? a : a - (a - desired) * 0.2f));
        }
    }
    float best = -100;
    check(!RncPedTargetSide(-1, true, true, -200, &best));
    check(RncPedTargetSide(1, true, true, -200, &best) && best == -1);
    check(!RncPedTargetSide(-1, false, true, -200, &best));
    check(!RncPedTargetSide(0, false, false, -200, &best));
    check(RncPedTargetSide(0, false, true, -200, &best) && best == 0);
}

struct Road { bool light, crossing; int calls; };
int query(void* state, int signal) {
    auto& road = *static_cast<Road*>(state);
    check(signal == (road.calls++ == 0));
    return signal ? road.light : road.crossing;
}

void navigation() {
    const int dx[] = {0, 1, 1, 1, 0, -1, -1, -1};
    const int dy[] = {1, 1, 0, -1, -1, -1, 0, 1};
    for (int i = 0; i < 8; ++i) {
        float score = -2;
        check(RncPedWanderLink(float(dx[i]), float(dy[i]), 0, 1, &score) == i);
        check(score == float(dy[i]));
    }
    float score = 0;
    check(RncPedWanderLink(2, 1, 0, 1, &score) == 1);
    check(RncPedWanderLink(-2, 1, 0, 1, &score) == 7);
    check(RncPedWanderLink(0, -1, 0, 1, &score) == -1);
    check(RncPedWanderLink(std::numeric_limits<float>::quiet_NaN(), 1, 0, 1, &score) == -1);
    check(score == 1);
    for (int mask = 0; mask < 64; ++mask) {
        const bool reverse = mask & 1, valid = mask & 2, obey = mask & 4, back = mask & 8;
        Road road{(mask & 16) != 0, (mask & 32) != 0, 0};
        const int expected = reverse ? RNC_PED_REVERSE : !valid ? RNC_PED_RETRY :
            obey && road.light ? RNC_PED_SIGNAL : obey && road.crossing ? RNC_PED_CROSS :
            back ? RNC_PED_REVERSE : RNC_PED_WALK;
        check(RncPedWalkTask(reverse, valid, obey, back, &road, query) == expected);
        check(road.calls == (reverse || !valid || !obey ? 0 : road.light ? 1 : 2));
    }
    for (int mask = 0; mask < 32; ++mask) {
        const bool defer = mask & 1, height = mask & 2, required = mask & 4;
        const bool overshot = mask & 8, projected = mask & 16;
        for (float d : {0.5f, 1.0f, 1.5f}) {
            bool done = d < 1 && !defer && height && (!required || overshot);
            if (!required && projected && !defer) done = true;
            check(RncPedArrived(d, 1, defer, height, required, overshot, projected) == int(done));
        }
    }
}

void travel() {
    for (int mask = 0; mask < 32; ++mask) {
        const bool aboard = mask & 1, wantsRide = mask & 2, matching = mask & 4;
        const bool board = mask & 8, leave = mask & 16;
        const int action = RncPedTravel(aboard, wantsRide, matching, board, leave);
        if (!aboard && !wantsRide) check(action == RNC_PED_ON_FOOT);
        if (!aboard && wantsRide) check(action == (board ? RNC_PED_BOARD : RNC_PED_WAIT));
        if (aboard && wantsRide && matching) check(action == RNC_PED_RIDE);
        if (aboard && !(wantsRide && matching)) check(action == (leave ? RNC_PED_LEAVE : RNC_PED_WAIT));
    }

    // Board together, transfer when the leader changes cars, then flee on foot.
    check(RncPedTravel(false, true, false, false, true) == RNC_PED_WAIT);
    check(RncPedTravel(false, true, false, true, true) == RNC_PED_BOARD);
    check(RncPedTravel(true, true, true, false, true) == RNC_PED_RIDE);
    check(RncPedTravel(true, true, false, true, true) == RNC_PED_LEAVE);
    check(RncPedTravel(true, false, false, false, false) == RNC_PED_WAIT);
    check(RncPedTravel(true, false, false, false, true) == RNC_PED_LEAVE);
    check(RncPedTravel(false, false, false, false, true) == RNC_PED_ON_FOOT);

    for (int n = 0; n <= 16; ++n) {
        const float gap = float(n) / 2;
        check(RncPedFollow(gap, 2, 6, true, false, true, false) ==
              (gap <= 2 ? RNC_PED_CLOSE : gap >= 6 ? RNC_PED_CATCH_UP : RNC_PED_TRACK));
        for (int mask = 0; mask < 8; ++mask) {
            const bool standing = mask & 1, visible = mask & 2, separated = mask & 4;
            const int expected = gap < 2 && !standing ? (visible ? RNC_PED_CLOSE : RNC_PED_PAUSE) :
                gap > 6 || separated ? RNC_PED_CATCH_UP : RNC_PED_TRACK;
            check(RncPedFollow(gap, 2, 6, false, standing, visible, separated) == expected);
        }
    }
}

void doors() {
    struct Probe { int flags; int leftCalls; };
    auto queryDoor = [](void* data, int which) -> int {
        auto& state = *static_cast<Probe*>(data);
        if (which == RNC_PED_LEFT_CLEAR) ++state.leftCalls;
        return state.flags & (1 << which);
    };
    for (int flags = 0; flags < 16; ++flags) {
        const bool left = flags & 1, right = flags & 2, protect = flags & 4, reserved = flags & 8;
        for (float distance : {1.0f, 2.0f, 3.0f}) {
            for (bool prefer : {false, true}) {
                Probe state{flags, 0};
                const int door = RncPedDriverDoor(distance, 2, prefer, &state, queryDoor);
                const bool leftFirst = prefer || distance < 2;
                if (!left && !right) check(door == RNC_PED_NO_DOOR);
                else if (left && (leftFirst || !right || protect || reserved)) check(door == RNC_PED_LEFT);
                else check(door == RNC_PED_RIGHT);
                if (!leftFirst && right && protect && reserved && !left) check(state.leftCalls == 2);
            }
        }
    }
    check(RncPedPassengerDoor(nullptr, 0) == RNC_PED_NO_DOOR);
    for (float a : {0.0f, 1.0f, 99.0f})
        for (float b : {0.0f, 1.0f, 99.0f})
            for (float c : {0.0f, 1.0f, 99.0f}) {
                const float choices[] = {a, b, c};
                check(RncPedPassengerDoor(choices, 3) == (a <= b && a <= c ? 0 : b <= c ? 1 : 2));
            }
    RncPedDoor row[] = {{7, 8, 0}, {2, 4, 0}, {11, 1, 0}, {4, 2, 0}};
    for (int i = 0; i < 4; ++i) {
        auto& other = row[i ^ 1];
        for (int mask = 0; mask < 16; ++mask) {
            other.occupied = mask & 1;
            const bool reserved = mask & 2, bypass = mask & 4, cross = mask & 8;
            const int alternate = RncPedAlternateExit(row, 4, row[i].id, reserved ? other.mask : 0, bypass, cross, 0);
            const bool blocked = !bypass && (other.occupied ? !cross : reserved);
            check(alternate == (blocked ? RNC_PED_NO_DOOR : other.id));
        }
    }
    check(RncPedAlternateExit(row, 4, 100, 0, false, true, 100) == 100);
    check(RncPedAlternateExit(row, 3, 11, 0, false, true, 0) == 0);
}

void reactions() {
    auto probe = [](void* data, int index, float* value) -> int {
        *value = static_cast<float*>(data)[index];
        return *value >= 0;
    };
    float obstacles[] = {5, -1, 4, 4, 6}, limit = 5;
    check(RncPedBlocker(1, &limit, false, obstacles, probe) == -1 && limit == 5);
    check(RncPedBlocker(1, &limit, true, obstacles, probe) == 0 && limit == 5);
    check(RncPedBlocker(5, &limit, false, obstacles, probe) == 2 && limit == 4);
    check(RncPedEscape(true, true, true, true) == RNC_PED_REPLAN);
    check(RncPedEscape(false, true, true, false) == RNC_PED_EXTEND);
    check(RncPedEscape(false, true, false, false) == RNC_PED_FINISH);
    check(RncPedEscape(false, false, false, true) == RNC_PED_FINISH);
    check(RncPedEscape(false, false, false, false) == RNC_PED_CONTINUE);

    RncPedThreats scan{20, 20, 0, 0};
    check(RncPedThreat(&scan, 16, true, false, false, false));
    check(!RncPedThreat(&scan, 9, true, true, false, true));
    check(!RncPedThreat(&scan, 9, false, true, false, false));
    check(RncPedThreat(&scan, 9, false, true, false, true));
    check(!RncPedThreat(&scan, 4, false, true, false, true));
    check(RncPedThreat(&scan, 25, false, true, true, false));
    check(!RncPedThreat(&scan, 25, true, true, true, false));
    check(RncPedThreat(&scan, 16, true, true, true, false));
    check(!RncPedThreat(&scan, 1, false, true, true, true));
    check(!RncPedThreat(&scan, 1, true, false, false, false));
    check(scan.confirmed && scan.suspected && scan.attacker == 4 && scan.nearest == 4);

    auto respond = [](void* state, int rank) -> int {
        *static_cast<int*>(state) |= 1 << rank;
        return rank == 2;
    };
    int calls = 0;
    check(RncPedReact(3, -1, -1, 0, &calls, respond) == -1 && calls == 0);
    check(RncPedReact(3, -1, -1, -1, &calls, respond) == -1 && calls == 8);
    calls = 0;
    check(RncPedReact(3, 2, -1, 1, &calls, respond) == -1 && calls == 8);
    check(RncPedReact(3, -1, -1, 1, &calls, respond) == 2 && calls == 12);
    calls = 0;
    check(RncPedReact(3, -1, 2, 1, &calls, respond) == 2 && calls == 4);
    check(RncPedReact(3, -1, 0, 1, nullptr, [](void*, int rank) -> int { return rank == 0; }) == 0);
}
}

int main() {
    steering();
    proximity();
    perception();
    navigation();
    travel();
    doors();
    reactions();
}
