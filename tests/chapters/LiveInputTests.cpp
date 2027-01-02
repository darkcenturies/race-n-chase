#include "LiveInput.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace rnc::live;

namespace {
void require(bool ok, int line) {
    if (!ok) {
        std::fprintf(stderr, "LiveInputTests failed at line %d\n", line);
        std::abort();
    }
}
#define CHECK(x) require((x), __LINE__)
bool close(float a, float b) { return fabsf(a-b)<0.00001f; }

struct Vec { float x,y,z; };
float dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
Vec target(Vec p, Vec f, float d) { return {p.x+f.x*d,p.y+f.y*d,p.z+f.z*d}; }
}

int main() {
    Input input{};
    int active=1, other=2;
    const Pair gain={-0.001f,0.002f};
    input.motion(5,6);
    input.follow(&active,gain,{1,2});
    CHECK(!input.owner);
    input.read();
    CHECK(input.pending.x==0 && input.pending.y==0);
    input.follow(&active,gain,{4,2});
    input.motion(2,3);
    input.motion(-1,-5);
    for (int i=0; i<=100; ++i) {
        const float u=float(i)/100;
        const Pair angle=input.correction(&active,u,input.pending);
        CHECK(close(angle.x + u * 4 * gain.x, 5 * gain.x));
        CHECK(close(angle.y + u * 2 * gain.y, 0));
        CHECK(input.pending.x==1 && input.pending.y==-2);
        CHECK(input.correction(&other,u,input.pending).x==0);
    }
    const Pair previous=input.correction(&active,1,input.pending);
    input.read();
    input.follow(&active,gain,{1,-2});
    const Pair next=input.correction(&active,0,input.pending);
    CHECK(previous.x==next.x && previous.y==next.y);
    input.motion(7,8);
    input.reset(); // cuts, lost focus, return from minimization
    CHECK(input.correction(&active,0,{1,1}).y==0 && input.pending.x==0);
    input.follow(&active,gain,{1,1});
    CHECK(!input.owner);

    Vec position={4,-3,1}, forward={0,1,0}, up={0,0,1}, right={-1,0,0};
    const Vec base=position, focus=target(base,forward,3);
    CHECK(orbit(right,forward,up,position,focus,base,0.5f,{0.04f,0.05f}));
    CHECK(forward.x<0 && forward.z>0);
    const Vec after=target(position,forward,3);
    CHECK(close(after.x,focus.x) && close(after.y,focus.y) && close(after.z,focus.z));
    CHECK(close(dot(forward,up),0) && close(dot(forward,right),0) && close(dot(right,up),0));
    CHECK(close(dot(forward,forward),1) && close(dot(up,up),1) && close(dot(right,right),1));
    CHECK(orbit(right,forward,up,position,focus,base,0.5f,{-0.04f,-0.05f}));
    CHECK(close(position.x,base.x) && close(position.y,base.y) && close(position.z,base.z));
    const auto old=forward;
    CHECK(!orbit(right,forward,up,position,focus,base,0.5f,{3,4}));
    CHECK(!orbit(right,forward,up,position,focus,base,0.5f,{std::numeric_limits<float>::quiet_NaN(),0}));
    CHECK(!orbit(right,forward,up,position,focus,base,0.5f,{0,0}));
    CHECK(!orbit(right,forward,up,position,focus,base,0,{0,0.1f}));
    CHECK(forward.x==old.x && forward.y==old.y && forward.z==old.z);
    forward={0,0.01f,0.99995f};
    CHECK(!orbit(right,forward,up,position,focus,base,0.5f,{0,0.05f}));
}
