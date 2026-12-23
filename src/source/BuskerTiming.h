#pragma once
#include <algorithm>
#include <cmath>

namespace Gta2kBuskerTiming {
// Follow elapsed playback time, not the decoder's quarter-second buffer fills.
// Call with a monotonic, fractional-second wall clock so high FPS loses no time.
class PlaybackClock {
    double position=0, previous=0, length=0;
    bool initialized=false, running=false;
    double Wrap(double value) const { return length>0?std::fmod(value,length):value; }
public:
    void Update(double now,bool playing,double duration=0){
        if(initialized && running)position+=std::max(0.,now-previous);
        previous=now;initialized=true;running=playing;
        if(duration>0)length=duration;
        position=Wrap(position);
    }
    double Seconds(double now) const {
        return Wrap(position+(initialized && running?std::max(0.,now-previous):0.));
    }
    void Reset(){*this=PlaybackClock{};}
};
class ApproachHint {
    bool shown=false;
public:
    bool Show(float distance,bool eligible){
        if(!eligible || distance>5.f)shown=false;
        if(eligible && distance<4.f && !shown){shown=true;return true;}
        return false;
    }
    void Reset(){shown=false;}
};
}
