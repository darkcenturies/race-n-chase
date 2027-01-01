#include "ContactCore.h"
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

namespace {
void check(float actual, float expected, const char* operation) {
    if (std::bit_cast<unsigned>(actual) != std::bit_cast<unsigned>(expected)) {
        std::fprintf(stderr, "%s mismatch: %.9g vs %.9g\n", operation, actual, expected);
        std::exit(1);
    }
}
}

int main() {
    std::mt19937 random(17);
    std::uniform_real_distribution<float> speed(-90.f, 90.f);
    std::uniform_real_distribution<float> mass(0.01f, 9000.f);
    std::uniform_real_distribution<float> fraction(0.f, 1.f);
    for (int i = 0; i < 50000; ++i) {
        const float a = speed(random), b = speed(random);
        const float ma = mass(random), mb = mass(random);
        const float center = (ma * a + mb * b) / (ma + mb);
        check(RncContactSpeed(ma, a, mb, b), center, "contact speed");
        const float sum = fraction(random) + fraction(random);
        check(RncContactRebound(center, a, sum, RNC_CONTACT_SUM),
              center - (a - center) * sum / 2.f, "elasticity sum");
        const float mean = sum * 0.5f;
        check(RncContactRebound(center, b, mean, RNC_CONTACT_MEAN),
              center - mean * (b - center), "mean elasticity");

        const float limit = fraction(random) * mass(random);
        for (int second = 0; second <= 1; ++second) {
            float x, y;
            RncContactFriction(center, ma, a, mb, b, limit, second, &x, &y);
            float pa = (center - a) * ma, pb = (center - b) * mb;
            if (pa < -limit) pa = -limit;
            if (second && pb > limit) pb = limit;
            check(x, pa, "friction A");
            check(y, pb, "friction B");
        }
        const float grip = fraction(random), loss = fraction(random);
        const float squared = a * a + b * b;
        check(RncContactSlipSquared(a, b), squared, "slip");
        if (squared <= grip * grip) continue;
        const float length = std::sqrt(squared);
        float x = a, y = b;
        RncContactTraction(&x, &y, grip, loss, length, RNC_TRACTION_LOSS_FIRST);
        check(x, a * (grip * loss / length), "lateral loss first");
        check(y, b * (grip * loss / length), "forward loss first");
        x = a;
        y = b;
        RncContactTraction(&x, &y, grip, loss, length, RNC_TRACTION_NORMALIZE_FIRST);
        check(x, a * (grip / length * loss), "lateral normalize first");
        check(y, b * (grip / length * loss), "forward normalize first");
    }
    check(RncContactSlipSquared(0.f, 0.f), 0.f, "stationary");
    float x, y;
    RncContactFriction(1.f, 1.f, 2.f, 1.f, 0.f, 0.f, 0, &x, &y);
    check(x, -0.f, "zero limit");
    check(y, 1.f, "uncapped second body");
    std::puts("Contact core passed 50000 randomized cases and boundary checks");
}
