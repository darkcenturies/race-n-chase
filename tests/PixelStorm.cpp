#include "../src/mod_api/PixelStorm.h"
#include <cassert>
#include <algorithm>
int main(){
    using namespace pixel_storm;
    Storm s{};
    for(unsigned t=0;t<10000;t+=10)assert(!s.advance(t,false,0,0,0,1,0));
    unsigned t=10000;
    while(!s.advance(t,true,0,0,0,1,0)){t+=10;assert(t<17300);}
    const auto key=s.seed;
    const auto light=s.light();
    assert(key && light>.5f);
    assert(!s.advance(t,true,0,0,0,0,1) && s.light()==light && !s.thunder());
    s.x=343;s.y=s.z=0;
    s.locate(0,0,0,0,1);
    assert(s.arrival==1000 && s.pan>.99f);
    s.advance(t+999,false,0,0,0,0,1);
    assert(!s.thunder() && !s.light() && s.seed==key);
    s.advance(t+1000,false,0,0,0,0,1);
    assert(s.thunder() && !s.thunder());
    s.advance(1,false,0,0,0,0,1);
    assert(!s.seed && !s.pending);
    static int16_t pcm[count],other[count];
    synthesise(pcm,key,.7f);synthesise(other,key,.7f);
    assert(std::equal(pcm,pcm+count,other));
    synthesise(other,key+1,.7f);
    assert(!std::equal(pcm,pcm+count,other));
    double head=0,tail=0;
    for(int i=0;i<rate;i++){
        head+=std::abs(pcm[i]);tail+=std::abs(pcm[count-1-i]);
    }
    assert(head>rate*500 && tail<head*.28 && !pcm[count-1]);
}
