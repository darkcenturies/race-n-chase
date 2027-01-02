#include "ParticleReplay.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
void check(bool ok, int line) {
    if (!ok) {
        std::fprintf(stderr, "Particle replay failed on line %d\n", line);
        std::abort();
    }
}
#define CHECK(condition) check((condition), __LINE__)
bool same(const RncParticlePose& a, const RncParticlePose& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z && a.size == b.size &&
        a.degrees == b.degrees && a.alpha == b.alpha && a.intensity == b.intensity && a.age == b.age;
}
}

int main() {
    const RncParticlePose from{0,8,2,2,350,240,64,1};
    const RncParticlePose to{4,0,-2,4,10,120,128,2};
    RncParticlePose result = to;
    RncParticleStep slot{};
    CHECK(!RncParticleSample(&slot,42,&to,0.5f,&result));
    slot.capture(42,1.f/30,from,to);
    CHECK(RncParticleSample(&slot,42,&to,0,&result) && same(result,from));
    CHECK(RncParticleSample(&slot,42,&to,1,&result) && same(result,to));
    const RncParticlePose half{2,4,0,3,0,180,96,1.5f};
    CHECK(RncParticleSample(&slot,42,&to,0.5f,&result) && same(result,half));
    CHECK(RncParticleSample(&slot,42,&to,0.25f,&result) && result.degrees==355);
    CHECK(RncParticleSample(&slot,42,&to,0.5f,&result) && same(result,half));
    CHECK(same(slot.start,from) && same(slot.end,to));

    // Recycled storage, skipped updates, externally modified live FX and invalid
    // input must all leave the native draw path and its caller's pose intact.
    CHECK(!RncParticleSample(&slot,43,&to,0.5f,&result));
    CHECK(!RncParticleSample(&slot,42,&to,-0.01f,&result));
    CHECK(!RncParticleSample(&slot,42,&to,1.01f,&result));
    CHECK(!RncParticleSample(&slot,42,&to,std::numeric_limits<float>::quiet_NaN(),&result));
    CHECK(!RncParticleSample(nullptr,42,&to,0.5f,&result));
    CHECK(!RncParticleSample(&slot,42,nullptr,0.5f,&result));
    CHECK(!RncParticleSample(&slot,42,&to,0.5f,nullptr));
    auto edited = to;
    edited.z = 20;
    CHECK(!RncParticleSample(&slot,42,&edited,0.5f,&result));
    edited = to;
    edited.age = 0;
    CHECK(!RncParticleSample(&slot,42,&edited,0.5f,&result));
    edited = to;
    edited.alpha = 0;
    CHECK(!RncParticleSample(&slot,42,&edited,0.5f,&result));
    slot.reset();
    CHECK(!RncParticleSample(&slot,42,&to,0.5f,&result));
    slot.capture(42,0,from,to);
    CHECK(!RncParticleSample(&slot,42,&to,0.5f,&result));
    slot.capture(42,1,to,from);
    CHECK(!RncParticleSample(&slot,42,&from,0.5f,&result));
    slot.capture(42,1,from,to);
    slot.start.x = std::numeric_limits<float>::infinity();
    CHECK(!RncParticleSample(&slot,42,&to,0.5f,&result));
    CHECK(same(result,half));

    // A native draw may wrap angles. The second sample must remain repeatable.
    auto reverse = from;
    reverse.age = to.age;
    slot.capture(0,1,to,reverse);
    reverse.degrees -= 360;
    CHECK(RncParticleSample(&slot,0,&reverse,0.25f,&result) && result.degrees==5);
    CHECK(RncParticleSample(&slot,0,&reverse,0.5f,&result) && result.degrees==0);
    slot.capture(1,1,to,to);
    CHECK(RncParticleSample(&slot,1,&to,0.2f,&result) && same(result,to));
    RncParticleTrail trail{};
    float length = 0, angle = 0;
    CHECK(!trail.replay(0,length,angle));
    trail.record(0,8,90);
    CHECK(trail.replay(0,length,angle) && length == 8 && angle == 90);
    CHECK(trail.replay(0,length,angle) && length == 8 && angle == 90);
    CHECK(!trail.replay(1,length,angle));
    trail.reset();
    CHECK(!trail.replay(0,length,angle));
    RncParticleStretch stretch{};
    int calls = 0;
    auto draw = [&]() { return float(++calls); };
    CHECK(stretch.sample(0,false,draw) == 1);
    CHECK(stretch.sample(0,true,draw) == 2);
    CHECK(stretch.sample(0,false,draw) == 1 && calls == 2);
    CHECK(stretch.sample(0,true,draw) == 2 && calls == 2);
    CHECK(stretch.sample(1,true,draw) == 3);
    stretch.reset();
    CHECK(stretch.sample(1,true,draw) == 4);
    CHECK(stretch.sample(1,false,draw) == 5);
}
