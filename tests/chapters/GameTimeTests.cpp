#include "GameTime.h"

#include <cmath>
#include <cstdio>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #x); return 1; } } while (0)

int main()
{
    static_assert(sizeof(RncGameTimeState) == 8, "Unexpected clock layout");
    static_assert(sizeof(RncGameTimeWeights) == 32, "Unexpected blend layout");
    RncGameTimeState clock{100, 23, 59, 0};
    CHECK(!RncGameTimeAdvance(&clock, 1100, 1000, 0, 0));
    CHECK(clock.seconds == 60 && clock.hours == 23 && clock.minutes == 59);
    CHECK(RncGameTimeAdvance(&clock, 1101, 1000, 0, 0));
    CHECK(clock.tick == 1100 && !clock.hours && !clock.minutes && !clock.seconds);
    CHECK(!RncGameTimeAdvance(&clock, 4200, 1000, 0, 0));
    CHECK(clock.tick == 2100 && clock.minutes == 1 && clock.seconds == 126);
    clock = {100, 23, 59, 0};
    CHECK(!RncGameTimeAdvance(&clock, 1101, 1000, 8, RNC_TIME_FROZEN));
    CHECK(!clock.hours && !clock.minutes && clock.tick == 1101);
    CHECK(!RncGameTimeAdvance(&clock, 5000, 1000, 0, RNC_TIME_FROZEN));
    CHECK(clock.tick == 5000 && clock.minutes == 0);
    CHECK(!RncGameTimeAdvance(&clock, 4999, 1000, 0, RNC_TIME_SIGNED));
    CHECK(clock.tick == 5000 && clock.minutes == 0);
    CHECK(!RncGameTimeAdvance(&clock, 5020, 1000, 0, RNC_TIME_FAST));
    CHECK(clock.minutes == 0);
    CHECK(!RncGameTimeAdvance(&clock, 5040, 1000, 0, RNC_TIME_FAST | RNC_TIME_FAST_STEP));
    CHECK(clock.tick == 5040 && clock.minutes == 1);
    CHECK(!RncGameTimeAdvance(&clock, 6500, 1000, 0, RNC_TIME_HOLD));
    CHECK(clock.tick == 5040 && clock.minutes == 1);
    clock = {0xffffff00u, 12, 0, 0};
    CHECK(!RncGameTimeAdvance(&clock, 800, 1000, 0, RNC_TIME_SIGNED));
    CHECK(clock.tick == 744 && clock.minutes == 1);
    CHECK(RncGameTimeMinutesUntil(23, 52, 0, 12) == 20);
    CHECK(RncGameTimeMinutesUntil(16, 1, 16, 1) == 0);
    CHECK(RncGameTimeInRange(23, 22, 5) && RncGameTimeInRange(0, 22, 5));
    CHECK(!RncGameTimeInRange(5, 22, 5) && !RncGameTimeInRange(7, 7, 7));
    CHECK(RncGameTimeInRange(7, 7, 10) && !RncGameTimeInRange(10, 7, 10));
    CHECK(RncGameTimePhase(59, 60) == 1.0f && RncGameTimePhase(15, 0) == 0.25f);
    CHECK(std::abs(RncGameTimePhase(30, 30) - 30.5f/60.0f) < 1e-6f);
    RncGameTimeWeights w{};
    RncGameTimeBlend(0.25f, 0.5f, &w);
    CHECK(w.first == 0.75f && w.second == 0.25f && w.previous == 0.5f && w.next == 0.5f);
    CHECK(w.joint[0] == 0.375f && w.joint[1] == 0.125f && w.joint[2] == 0.375f && w.joint[3] == 0.125f);
    // Keep source extrapolation following an overdue update.
    RncGameTimeBlend(1.25f, 1.0f, &w);
    CHECK(w.joint[2] == -0.25f && w.joint[3] == 1.25f);
    return 0;
}
