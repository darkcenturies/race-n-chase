#include "PedCore.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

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
}

int main() {
    steering();
    proximity();
}
