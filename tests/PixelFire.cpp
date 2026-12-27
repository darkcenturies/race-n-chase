// Standalone C++17 regression. No game data or renderer required.
#include "../src/engine/shared/PixelFire.h"
#include <cassert>
#include <array>
#include "../src/engine/shared/PixelThermalGrid.h"
#include "../src/modloader/services/SanAndreasWind.h"

int main()
{
    using namespace pixel_fire;
    static_assert(AttachedRows(10)==7);
    for(int n=2;n<=64;++n){
        const int rows=AttachedRows(n);
        assert(rows>=2 && rows<=n);
        for(int i=0;i<n;++i){
            const auto energy=AttachedEnergy(float(i)/(n-1));
            assert((energy>0)==(i<rows-1));
        }
    }
    for(auto source:{Source::Open,Source::Engine,Source::Pool,Source::Jet,Source::World,Source::Pedestrian}){
        const auto tuning=Tune(source);
        assert(tuning.radius>0 && tuning.height>0 && tuning.energy>0 && tuning.baseDrop<1);
        assert(tuning.plumeHeat>0 && tuning.stride>0);
        assert(OpenSmoke(source)==(source!=Source::Jet && source!=Source::Engine));
    }
    assert(Tune(Source::World).energy==Tune(Source::Open).energy*.32f);
    assert(Tune(Source::Pedestrian).radius<Tune(Source::Open).radius);
    assert(Tune(Source::Pool).baseDrop<Tune(Source::Open).baseDrop);
    assert(Tune(Source::Jet).stride==3 && Tune(Source::Jet).momentum>Tune(Source::Engine).momentum);
    assert(Tune(Source::Flash).energy>0 && !Tune(Source::Flash).stride && !OpenSmoke(Source::Flash));
    assert(!Tune(Source::Bay).energy && !OpenSmoke(Source::Bay));
    // A health-only hit sequence must show damage before native ignition.
    assert(!HealthVapour(1000) && !HealthVapour(801) && HealthVapour(800));
    assert(DamageMedium(Stage::Steam,753)==Stage::Steam);
    assert(DamageMedium(Stage::Steam,530)==Stage::HeavySteam);
    assert(DamageMedium(Stage::Steam,308)==Stage::Smoke);
    assert(DamageMedium(Stage::Steam,260)==Stage::Soot);
    assert(HealthVapour(250) && !HealthVapour(249) && !HealthVapour(0));
    assert(DamageMedium(Stage::Soot,750)==Stage::Soot);
    assert(DamageMedium(Stage::Smoke,1000)==Stage::Smoke);
    // A native puff belongs to a vehicle instance and its specific outlet.
    struct Outlet { int id; bool emitted; };
    const std::array<Outlet,2> outlets{{{43,true},{43,false}}};
    const SmokeClaim accepted{43,0},budgetedOut{43,1},reused{44,0},invalid{43,2};
    assert(accepted.replaced(outlets) && !budgetedOut.replaced(outlets));
    assert(!reused.replaced(outlets) && !invalid.replaced(outlets));
    assert(!SmokeClaim{}.replaced(outlets));
    const auto core=FireColour(.1f,1),rim=FireColour(.1f,0),tip=FireColour(1,1);
    assert(core.red==255 && core.green==255 && core.blue==255);
    assert(rim.red>rim.green && rim.green>rim.blue && rim.blue>tip.blue);
    assert(Ignition(0)==0 && Ignition(55)>.98f && Ignition(380)==0);
    for(unsigned i=56;i<=380;++i)assert(Ignition(i)<Ignition(i-1));
    // A bright centre fades into soft edges and tips, including when
    // many samples of the same profile span a covered engine.
    assert(CoreMask(.27f,0)==1 && CoreMask(.27f,.5f)==0);
    assert(CoreMask(.68f,0)==0 && CoreMask(.27f,-.2f)==CoreMask(.27f,.2f));
    for(int tick=0;tick<200;++tick){
        const float phase=tick*.137f;
        const auto base=FlameFold(0,phase),end=FlameFold(1,phase);
        assert(base.sway==0 && base.energy==0 && end.energy==0);
        for(int i=1;i<40;++i){
            const auto fold=FlameFold(i/40.f,phase);
            assert(fold.width>0 && fold.width<1.6f && std::abs(fold.sway)<.61f);
            assert(fold.energy>0 && fold.energy<=1);
        }
    }
    assert(UnderPanel(-.1f)==0 && UnderPanel(.05f)==0 && UnderPanel(.3f)==1);
    for(int i=1;i<=30;++i)
        assert(UnderPanel(i*.01f)>=UnderPanel((i-1)*.01f));
    assert(TextureHeight(false,0,1,1,0)==0);
    assert(TextureHeight(true,.35f,0,0,0)==0);
    assert(TextureHeight(true,.35f,1,1,0)>.35f);
    assert(std::abs(TextureHeight(true,.35f,1,1,1)-1)<1e-5f);
    assert(Refraction(0,0,1,0,1).weight==0 && Refraction(0,0,0,-1,1).weight==0);
    for(int i=0;i<100;++i){
        auto a=Refraction(float(i),2.f*i,0,0,0),b=Refraction(float(i),2.f*i,0,0,64);
        assert(a.weight==1 && std::abs(a.x)<6 && std::abs(a.y)<=4);
        assert(std::abs(a.x-b.x)<.001f && std::abs(a.y-b.y)<.001f);
    }
    static ThermalGrid air;
    for(int step=0;step<24;++step){
        air.fuel(0,0,0,1);
        air.step({1.f,0,0,0});
    }
    const auto lifted=air.sample(.32f,0,.7f,1);
    assert(lifted.z>0 && lifted.heat>0);
    assert(lifted.heat>air.sample(-.32f,0,.7f,1).heat);
    assert(air.sample(60,0,0,1).heat==0);
    const auto hot=air.sample(0,0,0,1);
    assert(air.evaporate(80,0,0,3)==0 && air.evaporate(0,0,0,0)==0);
    assert(air.sample(0,0,0,1).heat==hot.heat);
    const auto converted=air.evaporate(0,0,0,3);
    assert(converted>0 && converted<=3);
    const auto before=air.sample(0,0,0,1);
    assert(before.heat>=0 && before.heat<hot.heat);
    air.step({});
    assert(air.sample(0,0,0,0).heat==before.heat);
    for(int k=0;k<90;++k)air.step({});
    assert(air.sample(0,0,0,1).heat<.02f);
    air.clear();
    assert(air.sample(.32f,0,.7f,1).z==0);
    assert(air.evaporate(0,0,0,3)==0);
    float lo=0,hi=0;
    for(int i=0;i<240;++i){
        const auto old=air.sample(0,0,.2f,1);
        air.fuel(0,0,0,1);
        air.step({});
        assert(air.sample(0,0,.2f,0).heat==old.heat);
        if(i>90){
            const float y=air.sample(0,0,1,1).y;
            lo=std::min(lo,y);hi=std::max(hi,y);
        }
    }
    assert(lo<-.05f && hi>.05f);
    // A single patch feeds all connected edges. A hole in the sheet
    // relieves pressure locally. An uncovered deck bypasses the solve.
    auto checkFlow=[](bool hole){
        Underhood gas;
        for(int y=0;y<gas.side;y++)for(int x=0;x<gas.side;x++)
            if(!hole || x!=9 || y!=8)gas.cover(x,y,.04f);
        assert(!gas.feed(-1,5,1.f));
        if(hole)assert(!gas.feed(9,8,1.f));
        assert(gas.feed(8,8,1.f));
        float total=0,internal=0;
        bool edges[4]{};
        gas.solve(.1f,.1f,[&](int x,int y,int face,float,float mass){
            assert(mass>0 && std::isfinite(mass));
            int next=gas.at(x,y)+gas.step[face];
            assert(!gas.cells[next].mobility);
            if(next==gas.at(9,8))internal+=mass;
            else edges[face]=true;
            total+=mass;
        });
        assert(std::abs(total-1)<.00001f);
        for(bool edge:edges)assert(edge);
        assert(hole?internal>.3f:internal==0);
    };
    checkFlow(false);
    checkFlow(true);
    Underhood clear;
    assert(!clear.feed(3,3,1));
    clear.solve(.1f,.1f,[](int,int,int,float,float){assert(false);});
    for(int i=-100;i<100;i++){
        float sum=0;
        ScatterWake(float(std::sin(i)),float(std::cos(i)),.38f,[&](int bin,float mass){
            assert(bin>=0 && bin<WakeBins && mass>=0);
            sum+=mass;
        });
        assert(std::abs(sum-.38f)<1.e-6f);
    }
    assert(DoorOpening(0,false,true)==0 && DoorOpening(0,true,false)==1);
    assert(DoorOpening(.2f,false,true)>0 && DoorOpening(.2f,false,true)<DoorOpening(.9f,false,true));
    assert(DoorOpening(0,false,false)>DoorOpening(0,false,true));
    Cabin sealed,vented,draft,deep,openTop;
    for(int i=0;i<120;i++){
        sealed.advance(1.f/60,.36f,Stage::Smoke,0,0,0,true,0);
        vented.advance(1.f/60,.36f,Stage::Smoke,1,0,0,true,0);
        draft.advance(1.f/60,.36f,Stage::Smoke,.5f,.5f,0,true,0);
        openTop.advance(1.f/60,.36f,Stage::Smoke,0,0,0,false,0);
    }
    deep.advance(2,.36f,Stage::Smoke,0,0,0,true,0);
    assert(std::abs(deep.mass-sealed.mass)<.00001f);
    assert(sealed.mass>vented.mass && vented.mass>draft.mass && draft.mass>openTop.mass);
    for(auto stage:{Stage::Steam,Stage::HeavySteam,Stage::Smoke,Stage::Soot,Stage::Burning}){
        sealed.advance(.1f,.2f,stage,0,0,0,true,0);
        assert(Profile(sealed.medium).grey==Profile(stage).grey);
        sealed.advance(.1f,0,Stage::Steam,1,1,0,true,5);
        assert(sealed.medium==stage);
    }
    deep.advance(2,0,Stage::Steam,0,0,1,true,10);
    assert(deep.mass<.03f);
    const auto inside=Contain(.37f,.53f,.63f,-.2f,.4f);
    assert(inside.radius>0 && inside.height+inside.radius<.63f);
    assert(inside.radius<.4f && Contain(.2f,.5f,.2f,.3f,.6f).radius==0);
    for(const int fps:{30,60,120}){
        float plume[12]{};
        for(int frame=0;frame<fps*5;frame++){
            StreamStep step(1.f/fps,.071f);
            for(int j=11;j>0;j--)plume[j]=step.carry(plume[j],plume[j-1]);
            plume[0]=frame<fps*3?1.f:0.f;
            if(frame>=fps*2 && frame<fps*3)assert(plume[11]>.99f);
            if(frame==fps*3)assert(plume[11]>.99f);
        }
        assert(plume[11]<.001f);
    }
    BurnClock clock{};
    clock.update(UINT32_MAX-28,false,true);
    clock.update(26,true,false);
    clock.update(26,true,true); // damage and fire calls in the same frame
    assert(clock.start==UINT32_MAX-28 && Ignition(26u-clock.start)>.98f);
    clock.update(712,true,true);
    assert(clock.start==712);
    clock.update(725,false,true);
    assert(clock.start==725);
    for(int fps:{30,60,165,240}){
        int count=0;
        Heat heat{};
        for(int frame=1;frame<=fps;++frame){
            count+=Cinders(frame*1000/fps)-Cinders((frame-1)*1000/fps);
            heat.advance(1,1.f/fps);
        }
        assert(count==44 && heat.temperature>.99f && heat.rise>.8f && heat.rise<1.f);
        const float initial=heat.rise;
        for(int frame=1;frame<=fps*2;++frame)heat.advance(0,1.f/fps);
        assert(heat.temperature<.01f && heat.rise>initial && heat.rise<initial+.39f);
    }
    for(unsigned seed=0;seed<256;++seed){
        const auto a=Scatter(seed,0),b=Scatter(seed,1);
        assert(a.width>0 && a.life>.2f && a.life<=.78f && b.z>a.z);
        assert(a.x==Scatter(seed,0).x && b.z==Scatter(seed,1).z);
    }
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
    // A tilted panel favours its lifted side. Disconnected metal
    // receives nothing even when it is close to the source.
    Underhood tilted;
    for(int y=0;y<tilted.side;y++)for(int x=0;x<tilted.side;x++)
        if(x!=12)tilted.cover(x,y,.05f*y);
    for(int y:{7,8})assert(tilted.feed(5,y,.25f));
    float high=0,low=0,escaped=0;
    tilted.solve(.1f,.075f,[&](int x,int,int face,float,float mass){
        assert(x<12);
        escaped+=mass;
        if(face==2)low+=mass;
        if(face==3)high+=mass;
    });
    assert(high>low && std::abs(escaped-.5f)<.00001f);
    for(auto stage:{Stage::Steam,Stage::HeavySteam,Stage::Smoke,Stage::Soot,Stage::Burning,Stage::OpenFlame}){
        const auto profile=Profile(stage);
        const auto fresh=EngineCloud(stage,.5f,1),old=EngineCloud(stage,.8f*profile.life,1);
        assert(old.radius>fresh.radius && old.density<fresh.density && old.density>0);
        assert(EngineCloud(stage,0,1).density==0 && EngineCloud(stage,profile.life,1).density==0);
        assert((fresh.tint>0)==(stage==Stage::Burning || stage==Stage::OpenFlame));
        assert(old.tint==0);
    }
    assert(EngineCloud(Stage::OpenFlame,.18f,1).density==0);
    assert(EngineCloud(Stage::OpenFlame,.61f,1).density>EngineCloud(Stage::OpenFlame,.32f,1).density);
    assert(Profile(Stage::Soot).grey<Profile(Stage::Smoke).grey);
    assert(Fuel(Stage::Steam)==0 && Fuel(Stage::HeavySteam)==0);
    assert(Fuel(Stage::Smoke)<Fuel(Stage::Soot) && Fuel(Stage::Soot)<Fuel(Stage::Burning));
    const auto flash=Blast(0,1,1),curl=Blast(.4f,1,1),lastBlast=Blast(1,1,1);
    assert(flash.radius<curl.radius && curl.height<lastBlast.height && lastBlast.lift>curl.lift);
    assert(flash.energy>curl.energy && curl.energy>lastBlast.energy && Blast(.5f,1,0).energy==0);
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
