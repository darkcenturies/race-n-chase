#include "RawMouseState.h"
#include <atomic>
#include <barrier>
#include <cstdio>
#include <cstdlib>
#include <thread>

using namespace rnc::raw;
void require(bool ok, int line) {
    if (!ok) {
        std::fprintf(stderr,"RawMouseTests failed at line %d\n",line);
        std::abort();
    }
}
#define CHECK(x) require((x), __LINE__)

// Synthetic device registrations. No windows, device input or desktop access.
struct Device { unsigned usUsagePage,usUsage,dwFlags,hwndTarget; };
int main() {
    Device device[3]={{1,6,0,81}, {1,2,0,72}, {1,0,32,12}};
    CHECK((owner<Device,unsigned>(nullptr,0,72u)==Owner::Unknown));
    CHECK(owner(device,1,72u)==Owner::Free);
    CHECK(owner(device,2,72u)==Owner::Self);
    CHECK(owner(device,2,71u)==Owner::Other);
    CHECK(owner(device,3,72u)==Owner::Other);
    device[1].dwFlags=1;
    CHECK(owner(device,2,72u)==Owner::Other);
    device[1]={1,2,0,0};
    CHECK(owner(device,2,0u)==Owner::Other);

    Motion motion;
    motion.read(43);
    motion.packet(42,true,true,{99,2});
    motion.packet(44,false,true,{7,1});
    motion.packet(45,true,false,{3,8});
    CHECK(!motion.preview().x && !motion.preview().y);
    motion.packet(46,true,true,{2,5});
    motion.packet(47,true,true,{-1,-4});
    CHECK(motion.preview().x==1 && motion.preview().y==1);
    CHECK(motion.read(50).x==1 && motion.preview().y==0);
    motion.read(0xfffffffeu);
    motion.packet(1,true,true,{3,4});
    CHECK(motion.read(2).x==3);
    motion.packet(1,true,true,{45,3});
    CHECK(motion.preview().x==0);
    motion.packet(3,true,true,{INT32_MAX,INT32_MIN});
    motion.packet(3,true,true,{1,2});
    const auto full=motion.read(4);
    CHECK(full.x==INT32_MAX && full.y==INT32_MIN);

    Scale scale;
    float x=3,y=1;
    scale.choose({0,0},x,y);
    CHECK(x==3 && y==1);
    scale.step({4,-2},{2,-4});
    scale.choose({3,6},x,y);
    CHECK(x==6 && y==3);
    scale.choose({-3,7},x,y);
    CHECK(x==6 && y==3);

    // Every packet belongs to one game sample even with concurrent updates.
    std::atomic<bool> complete=false;
    std::thread producer([&]{
        for (int i=0;i<100000;++i) motion.packet(10,true,true,{1,-1});
        complete=true;
    });
    int total=0;
    while (!complete) {
        const auto d=motion.read(9);
        CHECK(d.x==-d.y);
        total+=d.x;
    }
    producer.join();
    total+=motion.read(11).x;
    CHECK(total==100000);

    // Race a packet against an advancing cutoff with an empty accumulator.
    // It may be consumed by this read or expire, but it must never arrive
    // in the following preview. Hold the next packet until that check.
    std::barrier rendezvous(2);
    constexpr unsigned end=100011;
    std::thread delayed([&]{
        for (unsigned i=11;i<end;++i) {
            rendezvous.arrive_and_wait();
            motion.packet(i,true,true,{1,-1});
            rendezvous.arrive_and_wait();
        }
    });
    for (unsigned i=11;i<end;++i) {
        rendezvous.arrive_and_wait();
        const auto d=motion.read(i+1);
        rendezvous.arrive_and_wait();
        CHECK((d.x==0 || d.x==1) && d.x==-d.y);
        const auto next=motion.preview();
        CHECK(next.x==0 && next.y==0);
    }
    delayed.join();
}
