#pragma once
#include <cmath>
#include <cstdint>

// One simulation-time event, shared by weather, the renderer and OpenAL.
// Keep a private random sequence so a storm cannot change traffic or missions.
namespace pixel_storm {
struct Storm {
    uint32_t rng=0,seed=0,last=0,age=0,wait=0,arrival=0;
    float x=0,y=0,z=0,pan=0,nearby=0;
    bool pending=false;
    float random(){
        rng=rng*1664525u+1013904223u;
        return float(rng>>8)*(1.f/16777216.f);
    }
    void strike(float eyeX,float eyeY,float eyeZ,float forwardX,float forwardY){
        seed=rng|1u;
        const float span=random()<.68f?1.12f:6.28f;
        const float angle=std::atan2(forwardY,forwardX)+(random()-.5f)*span;
        const float range=160+760*random();
        x=eyeX+range*std::cos(angle);
        y=eyeY+range*std::sin(angle);
        z=0;
        age=0;
        pending=true;
        wait=6800u+uint32_t(13200*random());
        locate(eyeX,eyeY,eyeZ,forwardX,forwardY);
    }
    void locate(float ex,float ey,float ez,float fx,float fy){
        float dx=x-ex,dy=y-ey,dz=z-ez;
        const float distance=std::sqrt(dx*dx+dy*dy+dz*dz);
        arrival=uint32_t(distance*(1000.f/343.f)+.5f);
        nearby=1.f/(1.f+distance*.002f);
        pan=(fy*dx-fx*dy)/(distance+.01f);
    }
    float light()const{
        if(!seed || age>600)return 0;
        // A short primary discharge and a weaker return along the same channel.
        float a=std::exp(-float(age)*.013f);
        unsigned gap=108u+(seed>>16)%64u;
        if(age>=gap && (seed&6u))a+=.56f*std::exp(-float(age-gap)*.018f);
        return (a<.009f?0.f:a)*(.54f+.67f*nearby);
    }
    bool advance(uint32_t now,bool rain,float ex,float ey,float ez,float fx,float fy){
        if(!rng || now<last || now-last>5000){
            *this=Storm{};
            rng=now|1u;
            last=now;
        }
        const unsigned dt=now-last;
        last=now;
        age+=dt;
        if(!rain)wait=0;
        else if(!wait)wait=2400u+uint32_t(4800*random());
        else if(dt>=wait && !pending){
            strike(ex,ey,ez,fx,fy);
            return true;
        }else wait=dt<wait?wait-dt:1;
        return false;
    }
    bool thunder(){
        if(!pending || age<arrival)return false;
        pending=false;
        return true;
    }
};
inline Storm storm;
}
