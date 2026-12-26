// Standalone C++17 regression. No game data or renderer required.
#include "../src/source/PixelFire.h"
#include <cassert>
#include "../src/mod_api/SanAndreasWind.h"

int main()
{
    using namespace pixel_fire;
    assert(Steering(0)==0 && Steering(.2f)==1 && Steering(1)==1);
    for(float a=0;a<1;a+=.01f)assert(Steering(a)<=Steering(a+.01f));
    assert(Exposure(0,0)==0 && Exposure(1,0)==1);
    assert(Exposure(0,.23f)>Exposure(0,.04f));
    for(float a=0;a<1;a+=.01f)assert(Exposure(a,.2f)<=Exposure(a+.01f,.2f));
    float extent[3]={},average[3]={};
    for(int i=0;i<Directions;++i){
        const auto p=TrianglePoint(i);
        const float weights[]={p.a,p.b,p.c};
        assert(std::abs(p.a+p.b+p.c-1.f)<.00001f);
        for(int j=0;j<3;++j){
            assert(weights[j]>=0 && weights[j]<=1);
            average[j]+=weights[j]/Directions;
            extent[j]=std::max(extent[j],weights[j]);
        }
        float low=10.f,high=0.f;
        for(int k=0;k<200;++k){
            const auto v=DancingFlame(k*.15f,i,p.b,p.c);
            assert(v.width>0 && v.height>0 && v.heat>0 && v.heat<=1.f);
            low=std::min(low,v.height);
            high=std::max(high,v.height);
        }
        assert(high-low>.65f);
    }
    for(int j=0;j<3;++j){
        assert(std::abs(average[j]-1.f/3)<.055f);
        assert(extent[j]>.68f);
    }
    const auto open=Trace(2.f,[](float,float&){return false;});
    assert(open.covered==0);
    for(int i=0;i<Directions;++i){
        // A rectangular intact bonnet, then a hole before the outer edge.
        const float a=6.2831853f*(i+.5f)/Directions;
        const float dx=std::abs(std::cos(a)),dy=std::abs(std::sin(a));
        const auto closed=Trace(2.f,[&](float d,float& z){
            z=.1f-.2f*d;
            return d*dx<.66f && d*dy<.74f;
        });
        const float edge=std::min(.66f/dx,.74f/dy);
        assert(closed.covered*closed.step>=edge);
        assert((closed.covered-1)*closed.step<edge);
        const auto tornPath=Trace(2.f,[](float d,float& z){
            z=.15f+d;
            return d<.3f || d>.5f;
        });
        assert(tornPath.covered==4 && tornPath.ceiling[3]>tornPath.ceiling[0]);
    }
    for(auto stage:{Stage::Steam,Stage::HeavySteam,Stage::Smoke,Stage::Soot,Stage::Burning}){
        const auto profile=Profile(stage);
        const auto fresh=EngineCloud(stage,.16f,1),old=EngineCloud(stage,.8f*profile.life,1);
        assert(old.radius>fresh.radius && old.density<fresh.density && old.density>0);
        assert(EngineCloud(stage,0,1).density==0 && EngineCloud(stage,profile.life,1).density==0);
        assert((fresh.tint>0)==(stage==Stage::Burning));
    }
    assert(Profile(Stage::Soot).grey<Profile(Stage::Smoke).grey);
    const auto fuel=Cool(.15f,true,1),soot=Cool(1.65f,true,1);
    assert(fuel.tint>Cool(.15f,false,1).tint && soot.tint==0);
    assert(Cool(1.f,true,1).tint>0 && Cool(1.f,true,1).tint<fuel.tint);
    assert(soot.radius>fuel.radius && soot.heat==0 && soot.density<fuel.density);
    assert(Cool(2.f,true,1).density==0 && Cool(2.f,false,1).density>0);
    assert(Cool(2.56f,false,1).density==0);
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
