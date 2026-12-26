#include "SceneryRoof.h"
#define CHECK(condition) do { if(!(condition))return __LINE__; } while(false)
using namespace Scenery;

int main(){
    std::vector<Point> pts={{0,0,8},{10,0,8},{10,6,8},{0,6,8},{0,0,0},{10,0,0},{10,6,0},{0,6,0}};
    std::vector<Face> walls={{1,0,4},{2,1,5},{3,2,6},{0,3,7}};
    auto top=caps(pts,walls);
    CHECK(top.size()==2);
    float area=0;
    for(auto f:top)area+=cross(pts[f[0]],pts[f[1]],pts[f[2]]);
    CHECK(area==120);
    auto open=walls;
    open.pop_back();
    CHECK(caps(pts,open).empty());
    CHECK(slab(pts,open).size()==2);
    auto courtyard=walls;
    for(auto& f:courtyard)std::swap(f[0],f[1]);
    CHECK(caps(pts,courtyard).empty());
    auto complete=walls;
    complete.insert(complete.end(),top.begin(),top.end());
    CHECK(caps(pts,complete).empty());
    CHECK(slab(pts,complete).empty());
    pts.push_back({0,0,8});
    walls[0][1]=8;
    CHECK(caps(pts,walls).size()==2);
    pts.push_back({4,6,8});
    pts.push_back({4,3,8});
    pts.push_back({0,3,8});
    pts.push_back({4,3,0});
    std::vector<Face> setback={{1,0,4},{2,1,5},{9,2,6},{10,9,12},{11,10,12},{0,11,4}};
    top=caps(pts,setback);
    CHECK(top.size()==4);
    area=0;
    for(auto f:top)area+=cross(pts[f[0]],pts[f[1]],pts[f[2]]);
    CHECK(area==96);
}
