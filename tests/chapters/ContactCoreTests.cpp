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

// Independent reference for the two native axis and tyre-limit orders.
void wheelCase(const RncWheelInput& in, float coast) {
    const bool braking = in.brake != 0.0f;
    const bool driving = !braking && in.thrust != 0.0f;
    const bool scaled = in.order == RNC_TRACTION_NORMALIZE_FIRST;
    float grip = in.adhesion * in.step;
    if (in.reducedGrip) {
        grip *= in.tractionLoss;
        if (in.spinning) grip *= in.spinLoss;
    }
    float right = 0.0f, forward = 0.0f;
    int state = RNC_WHEEL_ROLLING;
    if (in.sideSpeed != 0.0f) {
        right = -in.sideSpeed / in.contacts * in.sideShare;
        if (in.damaged) right += in.kick * in.sideShare;
    }
    if (driving) {
        forward = in.thrust;
        if (right > grip) right = grip;
        if (right < -grip) right = -grip;
    } else if (in.speed != 0.0f) {
        forward = -in.speed / in.contacts * in.forwardShare;
        const float brake = braking ? in.brake : coast;
        if (brake > grip) {
            if (std::fabs(in.speed) > in.lockSpeed) state = RNC_WHEEL_LOCKED;
        } else {
            if (forward > brake) forward = brake;
            if (forward < -brake) forward = -brake;
        }
    }
    const float squared = right * right + forward * forward;
    if (squared > grip * grip) {
        if (state != RNC_WHEEL_LOCKED) {
            bool spin = in.spinTest == RNC_SPIN_FORCE
                ? grip * in.spinThreshold < std::fabs(forward) : in.speed < in.spinThreshold;
            state = driving && spin ? RNC_WHEEL_SPINNING : RNC_WHEEL_SKIDDING;
        }
        float loss = in.alreadySkidding ? 1.0f : in.tractionLoss;
        if (state == RNC_WHEEL_SPINNING && (in.repeatSpinLoss || !in.alreadySkidding))
            loss *= in.spinLoss;
        const float length = std::sqrt(squared);
        const float factor = scaled ? grip / length * loss : grip * loss / length;
        forward *= factor;
        right *= factor;
        if (in.sideGrip < 1.0f) right *= in.sideGrip;
    } else if (in.sideGrip < 1.0f) {
        float side = in.sideGrip;
        if (!in.alreadySkidding) side *= in.tractionLoss;
        const float limit = scaled ? grip * grip * side * side : (grip * side) * (grip * side);
        if (squared > limit) right *= grip * side / std::sqrt(squared);
    }
    RncWheelForces out;
    const int calls = RncContactWheel(&in, &out);
    if (calls) check(out.forward, -in.speed / in.contacts * in.forwardShare, "coasting demand");
    RncResolveWheel(in, out, coast, [](float value) { return std::sqrt(value); });
    if (calls != int(!driving && !braking && in.speed != 0.f) || out.state != state ||
        out.driving != int(driving) || out.braking != int(braking) || out.reversing != int(!braking && in.thrust < 0.f)) {
        std::fputs("Wheel state mismatch\n", stderr);
        std::exit(1);
    }
    check(out.forward, forward, "wheel longitudinal");
    check(out.lateral, right, "wheel lateral");
    check(out.grip, grip, "wheel grip");
    const RncContactVector f{0.6f, -0.8f, 0.1f}, r{0.8f, 0.6f, 0.f};
    RncContactVector move, turn;
    const bool separate = RncWheelAxes(out, f, r, in.tractionLoss, 0.5f, in.order, move, turn);
    if (separate != (in.tractionLoss > 0.f && (braking || driving))) std::exit(1);
    const auto axis = [&](float x, float y, float linear, float angular) {
        const float total = forward * x + right * y;
        const float dive = braking ? in.tractionLoss : 0.5f * in.tractionLoss;
        check(linear, total, "wheel axis");
        check(angular, separate ? total - (scaled ? forward * (x * dive) : dive * forward * x) : total,
              "anti-dive axis");
    };
    axis(f.x, r.x, move.x, turn.x);
    axis(f.y, r.y, move.y, turn.y);
    axis(f.z, r.z, move.z, turn.z);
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
        const float impulse = (center - a) * ma;
        check(RncContactImpulse(center, a, ma, 0), impulse, "direct impact");
        check(RncContactImpulse(center, a, ma, 1), -impulse, "opposing impact");
        check(RncContactSurface(a, ma, mb), -a * ma < -mb ? -mb : -a * ma, "surface");
        float linear, angular;
        RncContactForces(a, b, ma, mb, center * center, &linear, &angular);
        check(linear, a * ma, "linear force");
        check(angular, b * (1.f / (center * center / mb + 1.f / ma)), "turn force");
        RncWheelInput in{};
        in.speed = i % 17 ? a * 0.01f : 0.f;
        in.sideSpeed = i % 13 ? b * 0.01f : 0.f;
        in.thrust = i % 3 ? speed(random) * 0.01f : 0.f;
        in.brake = i % 5 ? 0.f : fraction(random);
        in.adhesion = fraction(random);
        in.step = fraction(random) * 2.f;
        in.tractionLoss = fraction(random);
        in.sideGrip = i % 7 ? fraction(random) : 1.f;
        in.forwardShare = fraction(random);
        in.sideShare = fraction(random);
        in.kick = speed(random) * 0.01f;
        in.lockSpeed = 0.005f;
        in.spinThreshold = fraction(random);
        in.spinLoss = fraction(random);
        in.contacts = i % 4 + 1;
        in.damaged = i & 1;
        in.reducedGrip = i & 2;
        in.alreadySkidding = i & 4;
        in.spinning = i & 8;
        in.spinTest = (i >> 4) & 1;
        in.order = (i >> 5) & 1;
        in.repeatSpinLoss = i & 64;
        wheelCase(in, fraction(random));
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
