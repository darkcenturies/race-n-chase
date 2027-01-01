#include "Simulation.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "Failed line %d: %s\n", __LINE__, #test); return 1; } } while (false)

int main()
{
    using namespace rnc::sim;
    constexpr Clock midnight{100u, 23, 59};
    constexpr ClockInput tick{1101u, 1000u, 0, false, false, true, false, false};

    // Strict '>' boundary. Seconds may reach 60 before the clock rolls.
    auto input = tick;
    input.nowMs = 1100;
    auto time = advanceClock(midnight, input);
    CHECK(time.hours == 23 && time.minutes == 59 && time.seconds == 60);
    CHECK(!time.dayPassed && time.tick == 100);
    time = advanceClock(time, tick);
    CHECK(time.hours == 0 && time.minutes == 0 && time.seconds == 0);
    CHECK(time.dayPassed && time.tick == 1100);

    // One minute per call. A late update retains its debt.
    input.nowMs = 3600;
    time = advanceClock(midnight, input);
    CHECK(time.tick == 1100 && time.dayPassed && time.seconds == 150);
    time = advanceClock(time, input);
    CHECK(time.tick == 2100 && time.minutes == 1 && !time.dayPassed && time.seconds == 90);
    time = advanceClock(time, input);
    CHECK(time.tick == 3100 && time.minutes == 2 && time.seconds == 30);

    // A manually advanced hour drops excess minutes and skips the day stat.
    input.quickMinutes = 8;
    input.frozen = true;
    input.fast = true;
    time = advanceClock(midnight, input);
    CHECK(time.tick == input.nowMs && time.hours == 0 && time.minutes == 0 && !time.dayPassed);
    time = advanceClock({100u, 13, 51}, input);
    CHECK(time.hours == 13 && time.minutes == 59);
    input.quickMinutes = 0;
    time = advanceClock(midnight, input);
    CHECK(time.minutes == 59 && time.seconds == 0 && time.tick == input.nowMs && !time.dayPassed);

    // When a clock is held, retain the previous tick, even if a fast step is due.
    input.frozen = false;
    input.hold = true;
    time = advanceClock(midnight, input);
    CHECK(time.minutes == 59 && time.seconds == 210 && time.tick == 100 && !time.dayPassed);
    input.hold = false;
    input.nowMs = 140;
    input.fastStep = false;
    CHECK(!advanceClock(midnight, input).dayPassed);
    input.fastStep = true;
    time = advanceClock(midnight, input);
    CHECK(time.tick == 140 && time.dayPassed);
    input.fastStep = false;
    input.nowMs = 1800;
    CHECK(advanceClock(midnight, input).tick == 1800);

    // Small rewinds differ from a wrapping millisecond counter.
    input = tick;
    input.nowMs = 99;
    CHECK(advanceClock(midnight, input).dayPassed);
    input.signedElapsed = true;
    CHECK(!advanceClock(midnight, input).dayPassed);
    input.nowMs = 500;
    for (bool signedElapsed : {false, true}) {
        input.signedElapsed = signedElapsed;
        time = advanceClock({UINT32_MAX - 500u, 5, 59}, input);
        CHECK(time.hours == 6 && time.minutes == 0 && time.tick == 499);
    }
    input.minuteMs = 0;
    CHECK(advanceClock(midnight, input).tick == 100);

    // Sweep all boundaries of the day under different clock rates.
    for (unsigned rate : {17u, 500u, 1000u, 2000u}) {
        for (unsigned minute = 0; minute < 1440; ++minute) {
            Clock clock{0, static_cast<std::uint8_t>(minute / 60), static_cast<std::uint8_t>(minute % 60)};
            time = advanceClock(clock, {rate + 1, rate, 0, false, false, false, false, false});
            CHECK(time.hours * 60u + time.minutes == (minute + 1) % 1440);
            CHECK(time.dayPassed == (minute == 1439));
        }
    }

    // Some callers integrate the rate themselves, others consume a per-step angle.
    for (float step : {0.0f, .125f, .5f, 1.0f, 2.0f}) {
        for (float speed : {-3.75f, 0.0f, 6.25f}) {
            CHECK(wheelRotation(false, false, speed, .625f, -1.1f, step) == (-speed / .625f) * step);
            CHECK(wheelRotation(true, false, speed, 0, -1.1f, step) == -1.1f * step);
            CHECK(wheelRotation(false, true, speed, 0, -1.1f, step) == 0);
            CHECK(wheelRotation(true, false, speed, 0, -2.0f, step) == -2.0f * step);
        }
    }
    CHECK(std::signbit(wheelRotation(false, false, 0.0f, 1.0f, 0.0f, 1.0f)));
    return 0;
}
