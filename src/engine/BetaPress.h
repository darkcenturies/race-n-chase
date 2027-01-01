#pragma once
#include <cmath>
#include "CollectionFeatures.h"
#include "WorldLighting.h"
#include "RncPlugin.h"

// No permanent world or save state. The live menu publishes the active IDs.
namespace BetaPress {
inline bool Enabled(const char *id)
{
#ifdef INTEGRATED_BETA
    return CollectionFeatures::SessionPolicy("LinkedPlugins") && CollectionFeatures::Component(id, false) && RncPlugin::available(id);
#else
    return (CollectionFeatures::SessionPolicy("SessionPlugins")) &&
        CollectionFeatures::Component(id, false);
#endif
}
inline bool Doors() { return Enabled(CollectionFeatures::FeatureOwner("Doors")); }
inline bool Heads() { return Enabled(CollectionFeatures::FeatureOwner("Heads")); }
inline bool Blood() { return Enabled(CollectionFeatures::FeatureOwner("Blood")); }
inline bool Blast() { return Enabled(CollectionFeatures::FeatureOwner("Blast")); }
inline bool Walk() { return Enabled(CollectionFeatures::FeatureOwner("Walk")); }
// SetRealMoveAnim classifies exactly 1.0 as a run. Keep analogue
// deflections below the walk threshold and the existing acceleration.
inline float WalkTarget(float speed, bool held)
{
    if(!held)return speed;
    static auto walk=RncPlugin::resolve<float(*)(float,bool)>("PlayerWalk","WalkTarget");
    return walk ? walk(speed,held) : speed;
}
inline bool Recoil() { return Enabled(CollectionFeatures::FeatureOwner("Recoil")); }

inline bool Eligible(float speed2, float forward, float distance2)
{
    static auto eligible=RncPlugin::resolve<bool(*)(float,float,float)>("PoliceDoorCover","Eligible");
    return eligible && eligible(speed2,forward,distance2);
}

struct Kick {
    unsigned when = 0;
    bool active = false;
    float sample(unsigned now) const {
        static auto sample=RncPlugin::resolve<float(*)(unsigned)>("WeaponRecoil","Sample");
        return active && sample ? sample(now-when) : 0.f;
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
