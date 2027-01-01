bool BetaSessionDemo(bool wanted) { return wanted; }
#include <cassert>
#include <cstring>
#include "MapSpawns.h"

struct Point {
    float x,y,z;
    Point(float x,float y,float z):x(x),y(y),z(z){}
};

int main() {
    _putenv_s("GTA_COLLECTION_COMPONENTS","1");
    _putenv_s("GTA_COLLECTION_STORY_SESSION","1");
    _putenv_s("GTA_COLLECTION_ACTIVE","|beta-fulger-portland|");
    Point old(1140.6875f,-630.1875f,-100.f);
    auto p=old;
    float angle=0.f;
    {
        MapSpawns::Parking<Point> active(p,angle,106,true);
        assert(p.x==1156 && p.y==-604 && p.z==-100 && angle==90);
    }
    assert(!std::memcmp(&old,&p,sizeof(p)) && angle==0);
    {
        MapSpawns::Parking<Point> occupied(p,angle,106,false);
        assert(p.x==old.x && p.y==old.y);
    }
    {
        MapSpawns::Parking<Point> different(p,angle,105,true);
        assert(p.x==old.x && p.y==old.y);
    }
    Point van(1140.1875f,-621.5f,14.75f), medic(1136.75f,-617.75f,14.6875f);
    MapSpawns::Vehicle("other",106,van);
    MapSpawns::Vehicle("health",105,van);
    MapSpawns::Actor("health",106,van);
    MapSpawns::Actor("health",6,medic);
    assert(medic.x==1136.75f);
    assert(van.x==1140.1875f);
    MapSpawns::Vehicle("health",106,van);
    MapSpawns::Actor("health",5,medic);
    assert(van.x==1152 && van.y==-588.5f && van.z==-100);
    assert(medic.x==1149.5f && medic.y==-591);
    _putenv_s("GTA_COLLECTION_ACTIVE","|other|");
    MapSpawns::Parking<Point> classic(p,angle,106,true);
    assert(p.x==old.x && p.y==old.y && angle==0);
}
