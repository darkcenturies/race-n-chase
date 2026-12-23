#pragma once
#include <cmath>
#include "CollectionFeatures.h"

// No permanent world or save state. The live menu publishes the active IDs.
namespace BetaPress {
inline bool Enabled(const char *id)
{
#ifdef INTEGRATED_BETA
    return CollectionFeatures::LinkedBeta() && CollectionFeatures::Component(id, false);
#else
    return (CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory()) &&
        CollectionFeatures::Component(id, false);
#endif
}
inline bool Doors() { return Enabled("beta-door-cover"); }
inline bool Heads() { return Enabled("beta-detached-heads"); }
inline bool Blood() { return Enabled("beta-impact-blood"); }
inline bool Blast() { return Enabled("beta-blast-light"); }
inline bool Walk() { return Enabled("beta-player-walk"); }
// SetRealMoveAnim classifies exactly 1.0 as a run. Keep analogue
// deflections below the walk threshold and the existing acceleration.
inline float WalkTarget(float speed, bool held)
{
    return held && speed > .95f ? .95f : speed;
}
inline bool Recoil() { return Enabled("beta-shot-kick"); }

inline bool Eligible(float speed2, float forward, float distance2)
{
    return speed2 < .02f*.02f && distance2 >= 36.f && distance2 < 28.f*28.f &&
           forward > 0 && forward*forward > .36f*distance2;
}

struct Kick {
    unsigned when = 0;
    bool active = false;
    float sample(unsigned now) const {
        const unsigned age = now - when;
        if (!active || age > 245) return 0.f;
        const float u = age / 1000.f;
        const float t = u / .039f;
        const float pulse = age ? t * std::exp(1.f-t) : .21f;
        return pulse - .139f * std::exp(-((u-.189f)*(u-.189f))/.0012f);
    }
    void fire(unsigned now) { when = now; active = true; }
};
inline Kick kick;
struct Flash {
    float x,y,z,strength;
};
inline Flash flashes[4];
inline unsigned count;
inline void submit(float x,float y,float z,float strength)
{
    if(strength <= 0) return;
    unsigned i = count;
    if(count < 4) ++count;
    else {
        i=0;
        for(unsigned j=1;j<4;++j)
            if(flashes[j].strength < flashes[i].strength) i=j;
        if(strength <= flashes[i].strength) return;
    }
    flashes[i]={x,y,z,strength};
}
}
