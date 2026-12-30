// From a Developer PowerShell, in a temporary directory, run
// cl /nologo /std:c++17 /EHsc <repo>\tests\PlatformScenery.cpp
// PlatformScenery.exe
#include <cassert>
#include <cmath>
#include <algorithm>
#include <vector>

using uint32=unsigned;
using std::max;
using std::min;
#define Max max
#define Min min
constexpr int WORLD_MIN_X=-2048, WORLD_MIN_Y=-2048, WORLD_MAX_X=2048, WORLD_MAX_Y=6144;
constexpr int NUMSECTORS_X=64, NUMSECTORS_Y=128, MODELINFOSIZE=256;
constexpr int STREAM_OFFSET_TXD=MODELINFOSIZE, TXDSTORESIZE=64;
constexpr int STREAMSTATE_NOTLOADED=0, STREAMFLAGS_NOFADE=1, MITYPE_TIME=1;
constexpr int ENTITYLIST_BUILDINGS=0, ENTITYLIST_DUMMIES=1;
struct CVector {
    float x=0,y=0,z=0;
    CVector(float a=0,float b=0,float c=0): x(a),y(b),z(c) {}
    CVector operator+(CVector v) const {return {x+v.x,y+v.y,z+v.z};}
    CVector operator-(CVector v) const {return {x-v.x,y-v.y,z-v.z};}
    CVector operator*(float s) const {return {x*s,y*s,z*s};}
    void operator*=(float s) {*this=*this*s;}
    float MagnitudeSqr() const {return x*x+y*y+z*z;}
    float Magnitude() const {return std::sqrt(MagnitudeSqr());}
};
struct CEntity {
    bool bIsVisible=true,bIsBIGBuilding=false,bIsSubway=false,bStreamingDontDelete=false,dummy=false;
    int id=0;
    CVector at;
    int GetModelIndex() {return id;}
    bool IsDummy(){return dummy;}
    CVector GetPosition(){return at;}
    float GetBoundRadius(){return 0;}
};
struct CSimpleModelInfo {
    int txd=0;
    int GetTxdSlot(){return txd;}
    int m_numAtomics=1, m_isSubway=0, lights=0, type=0;
    float m_lodDistances[1]={100};
    bool IsSimple(){return true;}
    int GetNum2dEffects(){return lights;}
    int GetModelType(){return type;}
    float GetLargestLodDistance(){return m_lodDistances[0];}
    bool GetColModel(){return true;}
};
struct CTimeModelInfo:CSimpleModelInfo {
    int GetTimeOn(){return 0;}
    int GetTimeOff(){return 6;}
};
struct CPtrNode {CEntity* item; CPtrNode* next;};
struct CPtrList {CPtrNode* first;};
namespace CModelInfo {
    CTimeModelInfo models[MODELINFOSIZE];
    CSimpleModelInfo* GetModelInfo(int i){return &models[i];}
}
namespace CWorld {
    struct Sector {CPtrList m_lists[2];};
    Sector sectors[NUMSECTORS_Y][NUMSECTORS_X];
    int GetSectorIndexX(float x){return int((x-WORLD_MIN_X)/64);}
    int GetSectorIndexY(float y){return int((y-WORLD_MIN_Y)/64);}
    Sector* GetSector(int x,int y){
        assert(x>=0 && x<NUMSECTORS_X && y>=0 && y<NUMSECTORS_Y);
        return &sectors[y][x];
    }
}
namespace CClock {
    int minute=56;
    int GetHours(){return 23;}
    int GetMinutes(){return minute;}
    bool GetIsTimeInRange(int start,int end){return start<=GetHours() && GetHours()<end;}
}
namespace CTimer {
    uint32 frame=0;
    uint32 GetFrameCounter(){return frame;}
}
namespace CRenderer {bool m_loadingPriority=false;}
namespace CStreaming {
    bool ms_disableStreaming=false;
    int ms_numModelsRequested=0;
    struct Record {int m_loadState=0,m_size=1;};
    Record ms_aInfoForModel[STREAM_OFFSET_TXD+TXDSTORESIZE];
    std::vector<int> requests;
    void RequestModel(int id,int flags){
        assert(!ms_aInfoForModel[id].m_loadState);
        ms_aInfoForModel[id].m_loadState=1;
        ms_numModelsRequested+=2;
        requests.push_back(flags ? -id : id);
    }
}
#include "../src/engine/SceneryStream.inc"

int main(){
    using namespace SceneryPolicy;
    assert(select(120,100,260,Detail)==Detail);
    assert(select(124,100,260,Detail)==Middle);
    assert(select(120,100,260,Middle)==Middle);
    assert(select(108,100,260,Middle)==Detail);
    assert(select(168,100,260,Middle)==Middle);
    assert(select(171,100,260,Middle)==Distant);
    assert(select(160,100,260,Distant)==Distant);
    assert(select(155,100,260,Distant)==Middle);
    assert(select(110,100,100,Detail)==Detail);
    assert(reach(480,true,70)==520);
    // At Callahan Point road 116 is 379 units away while terrain 144
    // already hides the shell. Keep its asphalt through the handoff.
    assert(surfaceRange(220.f*1.524f,300.f*1.524f,false)>379.f);
    assert(surfaceRange(175.f*1.524f,300.f*1.524f,true)>393.5f);
    assert(surfaceRange(200.f,300.f,false)==300.f);
    assert(surfaceRange(400.f,600.f,false)==505.f);
    assert(surfaceRange(320.f,300.f,true)==320.f);

    // High detail uses the camera factor once. A later atomic must
    // still load before it starts fading, even without the scenery mod.
    const float zoom=1.8f*100.f/70.f;
    const float nearRange=300.f*zoom, old=nearRange*zoom;
    assert(sectorReach(old,nearRange,300.f*zoom,0,0,50)==nearRange+50);
    assert(sectorReach(old,nearRange,400.f*zoom,0,0,50)==400.f*zoom+50);
    assert(sectorReach(old,nearRange,500.f*zoom,0,0,50)==500.f*zoom+50);
    assert(sectorReach(old,nearRange,3000,0,0,50)==old);
    assert(sectorReach(300,300,500,0,0,50)==300);
    assert(sectorReach(1200,600,600,522,0,50)==677);
    assert(sectorReach(1200,600,600,0,522,50)==762);
    assert(sectorReach(610,600,600,0,522,50)==610);

    // High Y and the left world boundary exercise a rectangular sector grid.
    CVector eye(-2046,5090,0);
    CEntity scene[215];
    CPtrNode nodes[215];
    auto place=[&](int i,int id,float offset,bool dummy=false) {
        auto& e=scene[i];
        e.id=id;
        e.at=eye+CVector(offset,0,0);
        e.dummy=dummy;
        auto& first=CWorld::GetSector(CWorld::GetSectorIndexX(e.at.x),
                                     CWorld::GetSectorIndexY(e.at.y))->m_lists[dummy].first;
        nodes[i]={&e,first};
        first=&nodes[i];
    };
    using namespace CStreaming;
    using SceneryStream::prefetch;
    place(0,1,1);
    place(1,1,5);
    place(2,2,2);
    CModelInfo::models[2].txd=1;
    ms_aInfoForModel[STREAM_OFFSET_TXD+1].m_size=0;
    place(3,3,3);
    CModelInfo::models[3].type=MITYPE_TIME;
    place(4,4,179,true);
    CModelInfo::models[4].lights=1;
    place(5,5,210);
    prefetch(eye,true);
    assert((requests==std::vector<int>{-1,-4}));
    CModelInfo::models[2].txd=-1;
    requests.clear();
    CClock::minute=57;
    CTimer::frame=16;
    prefetch(eye,false);
    assert((requests==std::vector<int>{3}));
    // Motion anticipates further along the road than a stationary view.
    CTimer::frame++;
    prefetch(eye+CVector(8,0,0),false);
    assert(requests.back()==5);
    requests.clear();
    for(int id=6;id<215;++id)place(id,id,11+id*.25f);
    CTimer::frame++;
    ms_numModelsRequested=0;
    CRenderer::m_loadingPriority=true;
    prefetch(eye,false);
    CRenderer::m_loadingPriority=false;
    ms_disableStreaming=true;
    prefetch(eye,true);
    ms_disableStreaming=false;
    ms_numModelsRequested=9;
    prefetch(eye,false);
    assert(requests.empty());
    ms_numModelsRequested=0;
    prefetch(eye,false);
    assert((requests==std::vector<int>{6,7,8,9}));
    CTimer::frame+=16;
    prefetch(eye,false);
    assert(requests.back()==10 && ms_numModelsRequested==10);
    requests.clear();
    prefetch(eye,true);
    assert(requests.size()==160 && requests.front()==-11 && requests.back()==-170);
}
