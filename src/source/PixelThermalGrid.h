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
    unsigned head=0;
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
        head=0;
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
            auto& field=buffers[head][index(i,j,k)];
            field.heat=std::max(field.heat,energy*f);
        }
    }
    void step(Flow wind){
        const auto& src=buffers[head];
        auto& dst=buffers[head^1];
        // Backtrace through both the prevailing wind and our own
        // rising column. Cool and damp the transported quantities.
        interior([&](int x,int y,int z,int i){
            const auto v=(src[i]+wind)*(dt/spacing);
            auto a=lookup(src,x-v.x,y-v.y,z-v.z)*.957f;
            a.heat*=.992f;
            a.z+=dt*14.f*a.heat;
            dst[i]=a;
        });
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
        });
        head^=1;
    }
};
}
