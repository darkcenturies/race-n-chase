#include <cassert>
#include <cstring>
#include "BetaHospital.h"

struct Point {
    float x,y,z;
    Point(float x,float y,float z):x(x),y(y),z(z){}
};

int main() {
    _putenv_s("GTA_COLLECTION_COMPONENTS","1");
    _putenv_s("GTA_COLLECTION_BETA_STORY","1");
    _putenv_s("GTA_COLLECTION_ACTIVE","|beta-fulger-portland|");
    Point old(1140.6875f,-630.1875f,-100.f);
    auto p=old;
    float angle=0.f;
    {
        BetaHospital::Parking<Point> active(p,angle,true);
        assert(p.x==1156 && p.y==-604 && p.z==-100 && angle==90);
    }
    assert(!std::memcmp(&old,&p,sizeof(p)) && angle==0);
    {
        BetaHospital::Parking<Point> occupied(p,angle,false);
        assert(p.x==old.x && p.y==old.y);
    }
    Point van(1140.1875f,-621.5f,14.75f), medic(1136.75f,-617.75f,14.6875f);
    BetaHospital::Ambulance("other",van);
    assert(van.x==1140.1875f);
    BetaHospital::Ambulance("health",van);
    BetaHospital::Medic("health",medic);
    assert(van.x==1152 && van.y==-588.5f && van.z==-100);
    assert(medic.x==1149.5f && medic.y==-591);
    _putenv_s("GTA_COLLECTION_ACTIVE","|other|");
    BetaHospital::Parking<Point> classic(p,angle,true);
    assert(p.x==old.x && p.y==old.y && angle==0);
}
