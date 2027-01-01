#include "SimulationLoop.h"
#include <cstdio>
#include <string>

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "Check failed at %d: %s\n",__LINE__,#test); return 1; } } while (0)

static float wheelRate;
float ChapterWheelRate() { return wheelRate; }

namespace {
std::string logbook;
bool pausedForLoad,cutscene,playback,finishReplay;
int budget;
struct Thread { Thread* next; bool runnable; char id; };
int stopAfter;
Thread* removeNext;
}

int main() {
    const RncFrameOps frame = {
        []{logbook+='a';}, []{logbook+='b';}, []{logbook+='c'; return int(!pausedForLoad);},
        []{logbook+='d';}, []{logbook+='e';}, []{logbook+='f';}, []{logbook+='g';},
        []{logbook+='h';}, []{logbook+='i';},
        [](void* p){logbook+='j'; ++*static_cast<int*>(p);}, []{logbook+='k';},
        []{return int(cutscene);}, []{logbook+='l';}, []{return int(playback);},
        []{logbook+='m';}, []{logbook+='n';}, []{logbook+='o';}, []{logbook+='p';},
        []{logbook+='q'; if (finishReplay) playback=false;}, []{logbook+='r';},
        []{logbook+='s';}, []{logbook+='t';}, []{logbook+='u';}, []{logbook+='v';},
        []{logbook+='w';}, []{logbook+='x';}, []{logbook+='y';}, []{logbook+='z';},
        [](void* p){logbook+=*static_cast<int*>(p)==1 ? '!' : '?';}
    };
    CHECK(RncSimulate(&frame,&budget) && logbook=="abcdefghijklmnopqrstuvwxyz!");
    pausedForLoad=true;
    logbook.clear();
    CHECK(!RncSimulate(&frame,&budget) && logbook=="abc");
    pausedForLoad=false;
    cutscene=playback=true;
    logbook.clear();
    CHECK(RncSimulate(&frame,&budget) && logbook=="abcdefghijknopqrstuwxyz");
    logbook.clear();
    finishReplay=true;
    budget=0;
    CHECK(RncSimulate(&frame,&budget) && logbook=="abcdefghijknopqrstuvwxyz!");

    RncScriptOps vm = {
        []{return int(stopAfter==0);},
        [](void* p)->void*{return static_cast<Thread*>(p)->next;},
        [](void* p,void* step){
            auto& current=*static_cast<Thread*>(p);
            logbook+=current.id;
            current.next=nullptr;
            --stopAfter;
            ++*static_cast<int*>(step);
            if(removeNext) removeNext->runnable=false;
        },
        [](void* p){return int(static_cast<Thread*>(p)->runnable);}
    };
    Thread tail{nullptr,true,'B'}, head{&tail,true,'A'};
    int count=0;
    logbook.clear();
    stopAfter=3;
    RncRunScripts(&vm,&head,&count);
    CHECK(count==2 && logbook=="AB");
    head.next=&tail;
    RncRunScripts(&vm,&head,&count);
    CHECK(count==3 && logbook=="ABA");
    stopAfter=2;
    removeNext=head.next=&tail;
    RncRunScripts(&vm,&head,&count);
    CHECK(count==4 && logbook=="ABAA");
    CHECK(RncScriptReady(42,42));
    CHECK(!RncScriptReady(41,42));
    CHECK(RncScriptReady(0xfffffff0u,0));
    CHECK(!RncScriptReady(0xfffffff0u,8));
    CHECK(RncScriptReady(8,0xfffffff0u));
    count=0;
    RncRunUntilYield(&count, [](void* n){return int(++*static_cast<int*>(n)==7);});
    CHECK(count==7);
    wheelRate=-2;
    CHECK(RncWheelStep(1,0,0,0,2)==-4);
    wheelRate=-3;
    CHECK(RncWheelStep(1,0,0,0,2)==-6);
    CHECK(RncWheelStep(0,1,1,0,3)==0);
    CHECK(RncWheelStep(0,0,4,2,3)==-6);
}
