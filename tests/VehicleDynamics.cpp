#include <initializer_list>
#include "../src/modloader/api/RncPlugin.h"
#include "../mods/open_beta/native/VehiclePolicies.inc"
#include <cassert>
#include "../src/engine/integration/VehicleAudio.h"
using namespace VehicleDynamics;

int main()
{
    assert(Delay(500, 1000, 0, 0) == 675);
    assert(Delay(700, 1000, 1, 0) == 1245);
    assert(Delay(1800, 1000, 1, 1) == 2730);
    assert(Delay(700, 750, 0, 0) == 1475);
    assert(Delay(700, 500, 0, 1) == 2225);
    assert(Delay(1800, 200, 1, 1) == 3800);
    Starter crank{0xfffffff0, 40};
    assert(crank.running(23) && !crank.running(24));
    assert(Launch(.7f, 0) == .7f && Launch(.7f, .07f) > .7f);
    assert(Launch(.7f, .14f) == 1 && Launch(.7f, .5f) == 1);
    assert(!Severe(300, 1000, .32f) && Severe(400, 1000, .32f));
    assert(!Severe(400, 2000, .32f));
    Tyre puncture;
    assert(puncture.grip()==1 && puncture.radiusLoss()==0);
    puncture.update(true,true,false,675);
    assert(puncture.grip()>.82f && puncture.grip()<.84f);
    assert(puncture.scrape(true,.6f,1.f,50)==0);
    puncture.update(true,true,false,675);
    assert(puncture.compression(-.5f,.25f)==0 && puncture.compression(.36f,.13f)==0);
    assert(puncture.compression(.5f,.25f)==.5f*puncture.radiusLoss());
    assert(puncture.compression(.429f,.44f*.44f+.429f*.429f)==0);
    for(int id=0;id<VehicleAudio::Count;++id) {
        const auto pcm = VehicleAudio::Render(VehicleAudio::Voice(id));
        assert(pcm.size()>2000 && pcm.front()==0 && pcm.back()==0);
        int peak=0;
        for(int sample : pcm) if(std::abs(sample)>peak) peak=std::abs(sample);
        assert(peak>8000 && peak<30000);
    }
    assert(puncture.grip()>.65f && puncture.grip()<.67f);
    assert(puncture.scrape(true,0,1,100)==0);
    assert(puncture.scrape(true,.6f,0,100)==0);
    assert(puncture.scrape(false,.6f,1,100)==0);
    assert(puncture.scrape(true,.6f,1.25f,5000)<=3);
    puncture.update(false,false,false,20);
    assert(!puncture.sparks && !puncture.flat && puncture.grip()==1);
    for(int ms : {5,10,20,40}) {
        Tyre t;
        t.flat = 1;
        int emitted = 0;
        for(int elapsed=0;elapsed<2000;elapsed+=ms)
            emitted += t.scrape(true,.6f,1.f,float(ms));
        assert(emitted>=31 && emitted<=32);
        assert(!t.scrape(false,.6f,1.f,float(ms)) && !t.sparks);
        t = {};
        for(int i=0;i<30000/ms-1;i++) assert(!t.update(true,true,true,float(ms)));
        assert(t.flat == 1 && t.flame == 0);
        assert(!t.update(true,true,true,float(ms)) && t.flame > 0);
        assert(t.update(true,false,true,5500));
        assert(!t.update(false,false,true,0) && !t.flat && !t.flame);
        t.update(true,true,true,29950);
        t.update(true,false,true,100);
        assert(!t.driven && !t.flame);
        float coast = 0;
        assert(!CloseAfterCoast(coast,true,true,999));
        assert(!CloseAfterCoast(coast,true,false,1));
        assert(CloseAfterCoast(coast,true,true,1000));
    }
    assert(Driven('F',0) && Driven('F',2) && !Driven('F',1) && !Driven('F',3));
    assert(!Driven('R',0) && Driven('R',1) && !Driven('R',2) && Driven('R',3));
    for(int i=0;i<4;i++) assert(Driven('4',i) && !Driven('?',i));
    assert(Dynamics(Sedan).open && !Dynamics(Muscle).open);
    assert(Pitch(1,0,0)>0 && Pitch(0,1,0)<0 && Pitch(1,0,.1f)==0);
    assert(Pressure(.1f,false,0)==1 && Pressure(.1f,true,1)<Pressure(.1f,false,1));
    assert(Burn(.9f,true,20)>0 && !Burn(.4f,true,20) && !Burn(1,false,20));
    assert(CrashGain(.75f)>CrashGain(.1f));
    assert(DamageScale(true,1.3f,.7f)==1.3f && DamageScale(false,1.3f,.7f)==.7f);
}
