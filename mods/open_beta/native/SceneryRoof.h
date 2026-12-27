#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <vector>

namespace Scenery {
struct Point { float x,y,z; };
using Face = std::array<int,3>;
inline float cross(Point a,Point b,Point c) {
    return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
}
inline bool inside(Point a,Point b,Point c,Point p) {
    return cross(a,b,p)>=-.001f && cross(b,c,p)>=-.001f && cross(c,a,p)>=-.001f;
}
// A few solid slabs omit a party wall. Only these reviewed shapes can
// close across an open edge. Reject replacements with a finished top.
inline std::vector<Face> slab(const std::vector<Point>& p,const std::vector<Face>& faces) {
    if(p.empty())return {};
    float z=p.front().z;
    for(auto v:p)z=std::max(z,v.z);
    for(auto f:faces){
        auto a=p[f[0]],b=p[f[1]],c=p[f[2]];
        if(std::max({a.z,b.z,c.z})>=z-2 && cross(a,b,c)>.01f)return {};
    }
    std::map<std::array<float,2>,int> rim;
    for(int i=0;i<int(p.size());i++)
        if(p[i].z>=z-.10f)rim.emplace(std::array<float,2>{p[i].x,p[i].y},i);
    if(rim.size()<3 || rim.size()>128)return {};
    std::vector<int> hull;
    auto add=[&](int i,size_t start){
        while(hull.size()>=start+2 && cross(p[hull[hull.size()-2]],p[hull.back()],p[i])<=0)
            hull.pop_back();
        hull.push_back(i);
    };
    for(auto& row:rim)add(row.second,0);
    auto start=hull.size()-1;
    for(auto it=std::next(rim.rbegin());it!=rim.rend();++it)add(it->second,start);
    hull.pop_back();
    float area=0;
    std::vector<Face> fill;
    for(size_t j=2;j<hull.size();j++){
        area+=cross(p[hull[0]],p[hull[j-1]],p[hull[j]]);
        fill.push_back({hull[0],hull[j-1],hull[j]});
    }
    if(area<40)return {};
    return fill;
}
// Work only on closed top rims of outward-facing walls. Split UV seams
// share a position, so compare positions instead of vertex numbers.
inline std::vector<Face> caps(const std::vector<Point>& points,const std::vector<Face>& faces) {
    using Key=std::array<int,3>;
    std::map<Key,int> welded;
    std::map<int,std::vector<int>> next;
    std::vector<Face> roofs,result;
    auto vertex=[&](int i) {
        auto p=points[i];
        return welded.emplace(Key{int(std::round(p.x*50)),int(std::round(p.y*50)),
                                  int(std::round(p.z*2))},i).first->second;
    };
    for(auto f:faces) {
        auto area=cross(points[f[0]],points[f[1]],points[f[2]]);
        if(area>.01f) roofs.push_back(f);
        for(int j=0;j<3;j++) {
            int u=f[j], v=f[(j+1)%3];
            auto a=points[u],b=points[v],c=points[f[(j+2)%3]];
            float length=std::hypot(a.x-b.x,a.y-b.y);
            if(length<.02f || std::abs(a.z-b.z)>.35f || a.z<c.z+2 ||
               std::abs(area)>.05f*length*(a.z-c.z)) continue;
            // Reverse the wall edge to wind the new face upwards.
            int from=vertex(v),to=vertex(u);
            auto& out=next[from];
            if(from!=to && std::find(out.begin(),out.end(),to)==out.end()) out.push_back(to);
        }
    }
    for(auto& entry:next) {
        int start=entry.first,at=start;
        std::vector<int> ring;
        do {
            auto edge=next.find(at);
            if(edge==next.end() || edge->second.size()!=1 || at<start ||
               std::find(ring.begin(),ring.end(),at)!=ring.end()) break;
            ring.push_back(at);
            at=edge->second.front();
        } while(at!=start && ring.size()<=128);
        if(at!=start || ring.size()<3 || ring.size()>128) continue;
        float area=0;
        for(size_t j=2;j<ring.size();j++)
            area+=cross(points[start],points[ring[j-1]],points[ring[j]]);
        if(area<40) continue; // clockwise courtyard or a small fixture
        // Ear clipping preserves setbacks. Reject ambiguous/self-touching rims.
        std::vector<Face> fill;
        while(ring.size()>=3) {
            bool clipped=false;
            for(size_t i=0;i<ring.size();i++) {
                int a=ring[(i+ring.size()-1)%ring.size()],b=ring[i],c=ring[(i+1)%ring.size()];
                float turn=cross(points[a],points[b],points[c]);
                if(turn<-.001f) continue;
                if(turn>.001f) {
                    bool blocked=false;
                    for(int k:ring) if(k!=a && k!=b && k!=c &&
                        inside(points[a],points[b],points[c],points[k])) { blocked=true; break; }
                    if(blocked) continue;
                    fill.push_back({a,b,c});
                }
                ring.erase(ring.begin()+i);
                clipped=true;
                break;
            }
            if(!clipped) break;
        }
        if(ring.size()>=3 || fill.empty()) continue;
        // A parapet around an existing roof is not a hole. Test triangle
        // centroids against upward surfaces, including other tiers above.
        float covered=0;
        for(auto f:fill) {
            auto a=points[f[0]],b=points[f[1]],c=points[f[2]];
            Point p{(a.x+b.x+c.x)/3,(a.y+b.y+c.y)/3,a.z};
            for(auto r:roofs) {
                auto x=points[r[0]],y=points[r[1]],z=points[r[2]];
                if(std::max({x.z,y.z,z.z})>=p.z-2 && inside(x,y,z,p)) {
                    covered+=cross(a,b,c); break;
                }
            }
        }
        if(covered<.20f*area) {
            result.insert(result.end(),fill.begin(),fill.end());
            roofs.insert(roofs.end(),fill.begin(),fill.end());
        }
    }
    return result;
}
}
