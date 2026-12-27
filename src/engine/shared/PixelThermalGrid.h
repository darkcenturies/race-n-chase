#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// A small Eulerian volume around each cluster of nearby heat sources.
// The module already transports its smoke through the ambient air. Only
// the extra velocity due to buoyancy and entrainment is stored here.
// See GPU Gems 3, chapter 30, for advection and pressure projection.
namespace pixel_fire {
struct Flow {
    float x=0,y=0,z=0,heat=0;
    Flow operator+(Flow b)const{return {x+b.x,y+b.y,z+b.z,heat+b.heat};}
    Flow operator*(float s)const{return {x*s,y*s,z*s,heat*s};}
};
class ThermalGrid {
    static constexpr int n=18,plane=n*n,total=n*plane;
    static constexpr float spacing=.36f;
    using Volume=std::array<Flow,total>;
    using Scalar=std::array<float,total>;
    Volume buffers[2]{};
    Scalar pressure[2]{},divergence{};
    // Curl uses its fourth component for magnitude, separate from heat.
    Volume curl{};
    Scalar injection{};
    unsigned head=0;
    std::uint32_t tick=0;
    // Unresolved combustion varies smoothly over a few simulation steps.
    // Key this forcing to a source cell, never to the draw order or camera.
    static float fluctuation(unsigned key,unsigned step){
        unsigned h=key*0x85ebca6bu+step*0x9e3779b9u;
        h^=h>>16; h*=0x7feb352du; h^=h>>15; h*=0x846ca68bu; h^=h>>16;
        return float(h>>8)*(2.f/16777216.f)-1.f;
    }
    float pulse(unsigned key)const{
        const unsigned k=tick/6;
        const float u=float(tick%6)/6.f;
        const float t=u*u*(3.f-2.f*u);
        return (1-t)*fluctuation(key,k)+t*fluctuation(key,k+1);
    }
    // Restore circulation lost by trilinear advection. The confinement
    // force is proportional to grad(|curl|) x curl (GPU Gems, ch. 38).
    // Scalar factors of cell size cancel against the confinement length.
    void confine(Volume& v){
        interior([&](int,int,int,int i){
            const auto dx=v[i+1]+v[i-1]*-1.f;
            const auto dy=v[i+n]+v[i-n]*-1.f;
            const auto dz=v[i+plane]+v[i-plane]*-1.f;
            const float a=dy.z-dz.y,b=dz.x-dx.z,c=dx.y-dy.x;
            curl[i]={a,b,c,std::sqrt(a*a+b*b+c*c)};
        });
        interior([&](int,int,int,int i){
            const auto w=curl[i];
            const float x=curl[i+1].heat-curl[i-1].heat;
            const float y=curl[i+n].heat-curl[i-n].heat;
            const float z=curl[i+plane].heat-curl[i-plane].heat;
            const float f=dt*3.4f*std::min(1.f,v[i].heat*4.f)/std::sqrt(.001f+x*x+y*y+z*z);
            v[i].x+=f*(y*w.z-z*w.y);
            v[i].y+=f*(z*w.x-x*w.z);
            v[i].z+=f*(x*w.y-y*w.x);
        });
    }
    static int index(int x,int y,int z){return x+n*y+plane*z;}
    static Flow lookup(const Volume& data,float x,float y,float z){
        if(!(x>=0 && x<n-1 && y>=0 && y<n-1 && z>=0 && z<n-1))return {};
        const int i=int(x),j=int(y),k=int(z);
        const auto* v=data.data()+index(i,j,k);
        x-=i;y-=j;z-=k;
        const auto slab=[&](int a){
            return (v[a]*(1-x)+v[a+1]*x)*(1-y)+(v[a+n]*(1-x)+v[a+n+1]*x)*y;
        };
        return slab(0)*(1-z)+slab(plane)*z;
    }
    template<class Compute> static void interior(Compute compute){
        for(int z=1;z<n-1;++z)for(int y=1;y<n-1;++y)for(int x=1;x<n-1;++x)
            compute(x,y,z,index(x,y,z));
    }
public:
    static constexpr float dt=1.f/30.f;
    void clear(){
        for(auto& volume:buffers)volume.fill({});
        injection.fill(0);
        tick=head=0;
    }
    // Local coordinates in metres, with two cells of clearance below
    // the burning surface and an open boundary above the plume.
    Flow sample(float x,float y,float z,float fraction)const{
        x=x/spacing+8.5f;y=y/spacing+8.5f;z=z/spacing+3.5f;
        return lookup(buffers[head],x,y,z)*fraction+lookup(buffers[head^1],x,y,z)*(1-fraction);
    }
    void fuel(float x,float y,float z,float energy){
        x=x/spacing+8.5f;y=y/spacing+8.5f;z=z/spacing+3.5f;
        if(!(x>0 && x<n-1 && y>0 && y<n-1 && z>0 && z<n-1))return;
        for(int k=std::max(1,int(z)-1);k<=std::min(n-2,int(z)+2);++k)
        for(int j=std::max(1,int(y)-1);j<=std::min(n-2,int(y)+2);++j)
        for(int i=std::max(1,int(x)-1);i<=std::min(n-2,int(x)+2);++i){
            const float dx=x-i,dy=y-j,dz=z-k;
            const float f=std::max(0.f,1.f-.35f*(dx*dx+dy*dy+dz*dz));
            auto& value=injection[index(i,j,k)];
            value=std::max(value,std::min(energy,1.3f)*f);
        }
    }
    // A landing parcel cools only the hot cells inside its splash footprint.
    // Energy units are visual. The returned volume is removed from runoff.
    float evaporate(float x,float y,float z,float litres){
        if(!(litres>0) || !std::isfinite(litres))return 0;
        x=x/spacing+8.5f;y=y/spacing+8.5f;z=z/spacing+3.5f;
        if(!(x>-3 && x<n+3 && y>-3 && y<n+3 && z>-3 && z<n+3))return 0;
        const float strength=std::min(1.f,litres*.25f);
        float used=0;
        for(int k=std::max(1,int(z)-2);k<=std::min(n-2,int(z)+3);++k)
        for(int j=std::max(1,int(y)-2);j<=std::min(n-2,int(y)+3);++j)
        for(int i=std::max(1,int(x)-2);i<=std::min(n-2,int(x)+3);++i){
            const float dx=x-i,dy=y-j,dz=z-k;
            const float w=std::max(0.f,1.f-(dx*dx+dy*dy+dz*dz)/9.f);
            auto& heat=buffers[head][index(i,j,k)].heat;
            const float removed=std::min(heat*w*strength,(litres-used)*100.f);
            heat-=removed;
            used=std::min(litres,used+removed*.01f);
        }
        return used;
    }
    void step(Flow wind){
        const auto& src=buffers[head];
        auto& dst=buffers[head^1];
        const float draftX=pulse(0),draftY=pulse(1);
        // Backtrace through both the prevailing wind and our own
        // rising column. Cool and damp the transported quantities.
        interior([&](int x,int y,int z,int i){
            const auto v=(src[i]+wind)*(dt/spacing);
            auto a=lookup(src,x-v.x,y-v.y,z-v.z)*.964f;
            a.heat*=.988f;
            // Keep the entire previous state intact for interpolation.
            // Overlapping emitters feed a cell only once per fixed step.
            const float source=injection[i];
            if(source>0.f){
                const float burn=std::min(1.3f,source*(.93f+.47f*pulse(3*i)));
                a.heat=std::max(a.heat,burn);
                const float impulse=dt*9.f*burn;
                a.x+=impulse*(draftX+.72f*pulse(3*i+1));
                a.y+=impulse*(draftY+.72f*pulse(3*i+2));
                injection[i]=0;
            }
            a.z+=dt*16.f*a.heat;
            dst[i]=a;
        });
        ++tick;
        confine(dst);
        // Paired backward divergence / forward pressure gradient.
        // Scale pressure in cell units so the spacing factors cancel.
        interior([&](int,int,int,int i){
            divergence[i]=dst[i].x-dst[i-1].x+dst[i].y-dst[i-n].y+dst[i].z-dst[i-plane].z;
        });
        pressure[0].fill(0);
        for(int pass=0;pass<6;++pass){
            const auto& p=pressure[pass&1];
            auto& q=pressure[(pass+1)&1];
            interior([&](int,int,int,int i){
                q[i]=(p[i-1]+p[i+1]+p[i-n]+p[i+n]+p[i-plane]+p[i+plane]-divergence[i])/6.f;
            });
        }
        const auto& p=pressure[0];
        interior([&](int,int,int,int i){
            dst[i].x-=p[i+1]-p[i];
            dst[i].y-=p[i+n]-p[i];
            dst[i].z-=p[i+plane]-p[i];
            // Avoid transporting residual momentum more than a cell
            // per fixed step. Ambient wind is external to this bound.
            auto& a=dst[i];
            const float speed2=a.x*a.x+a.y*a.y+a.z*a.z;
            if(speed2>49.f){
                const float scale=7.f/std::sqrt(speed2);
                a.x*=scale;a.y*=scale;a.z*=scale;
            }
        });
        head^=1;
    }
};
}
