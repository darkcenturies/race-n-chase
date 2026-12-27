#include "RncPlugin.h"
#include <cmath>

struct Stop { int officer, car, door; unsigned start; bool active; };
static Stop stops[16];
static unsigned next;

RNC_EXPORT bool Eligible(float speed2, float forward, float distance2) {
    return speed2 < .02f*.02f && distance2 >= 36.f && distance2 < 28.f*28.f &&
           forward > 0 && forward*forward > .36f*distance2;
}

RNC_EXPORT void Begin(int officer, int car, int door, unsigned now) {
    stops[next++ % 16]={officer,car,door,now,true};
}

RNC_EXPORT bool Hold(int officer, unsigned now, void* context,
                     bool (*query)(void*,int,int,float&,float&,float&)) {
    for (auto& s : stops) {
        if (!s.active) continue;
        if (now-s.start >= 3400u) { s.active=false; continue; }
        if (s.officer!=officer) continue;
        float side, forward, z;
        s.active = query(context,s.car,s.door,side,forward,z) &&
            side>=.72f && side<=2.5f && std::abs(forward)<=1.55f && std::abs(z)<=1.8f;
        if(s.active) return true;
    }
    return false;
}
