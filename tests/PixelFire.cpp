// Standalone C++17 regression. No game data or renderer required.
#include "../src/source/PixelFire.h"
#include <cassert>
#include "../src/mod_api/SanAndreasWind.h"

int main()
{
    using namespace pixel_fire;
    const auto first = sa_wind::Sample(1,0);
    assert(std::abs(first.x-5.f)<.0001f && std::abs(first.y-3.5f)<.0001f && std::abs(first.z-.6f)<.0001f);
    assert(sa_wind::Sample(.5f,0).x==2.25f);
    for (unsigned ms=0;ms<32768;++ms) {
        const auto a=sa_wind::Sample(1,ms), b=sa_wind::Sample(1.5f,ms+32768);
        assert(a.x==b.x && a.y==b.y && a.z==b.z);
        const auto calm=sa_wind::Sample(0,ms);
        assert(!calm.x && !calm.y && !calm.z);
    }
    for (unsigned ms = 0; ms < 60000; ms += 5) {
        const auto fire = Illuminate(.85f, ms, 7);
        const auto small = Illuminate(.4f, ms, 7);
        const auto repeat = Illuminate(.85f, ms + 60000, 7);
        assert(fire.red == repeat.red && fire.green == repeat.green);
        assert(fire.red > 1.f && fire.red > fire.green && fire.green > fire.blue);
        assert(fire.blue > 0 && fire.height > .5f && fire.height < 1.f);
        assert(small.radius < fire.radius && small.red < fire.red);
        assert(Illuminate(0, ms, 0).red == 0);
    }
    for (bool spill : {false, true}) {
        assert(Flash(-1, spill).red == 0);
        const int end = spill ? 310 : 680;
        assert(Flash(end, spill).red == 0);
        for (int i = 0; i < end; ++i) {
            const auto light = Flash(i, spill);
            assert(light.red > Flash(i + 1, spill).red);
            assert(light.red > light.green && light.green > light.blue);
        }
    }
    // Sample one particle through a 32-bit game clock wrap at different rates.
    constexpr std::uint32_t start = UINT32_MAX - 200;
    for (int fps : {30, 60, 165, 240}) {
        float previous = 1.f;
        for (int frame = 0; frame <= fps; ++frame) {
            const auto age = frame * 1000 / fps;
            const auto f = Shape(start + age, start + 750, 750, 255);
            assert(f.width > 0 && f.height > 0 && std::abs(f.lean) <= .34f);
            assert(f.heat >= 0 && f.heat <= previous);
            if (age >= 750) assert(f.heat == 0);
            previous = f.heat;
        }
    }
    assert(Shape(1, 100, 0, 0).heat == 0);
}
