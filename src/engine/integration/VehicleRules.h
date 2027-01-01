#pragma once
#include "ModData.h"
#include "CollectionFeatures.h"
#include <map>
#include <iterator>
#include <cstdio>
#include <cstring>

// Rules are looked up against the model that actually reached the streamer.
// Names, selected components and slot IDs alone cannot identify a replacement.
namespace VehicleRules {
inline char Fold(char c) { return c>='A' && c<='Z' ? char(c-'A'+'a') : c; }
inline bool Same(const char* a, const char* b)
{
    while (*a && Fold(*a)==Fold(*b)) { ++a; ++b; }
    return *a==*b;
}
using Row = std::vector<std::string>;
inline const Row* Find(const char* type, const char* model, size_t count)
{
    for (const auto& r : ModData::Rows("vehicles"))
        if (r.size()==count && r[0]==type && Same(r[1].c_str(),model)) return &r;
    return nullptr;
}

inline std::map<std::string,bool,std::less<>> matched;
inline void Stream(const char* name, const unsigned char* bytes, size_t length, const char* file)
{
    if (!name) return;
    auto& ok=matched[name];
    ok=false;
    const auto* r=Find("mesh",name,4);
    int size;
    if (!r || !ModData::Integer((*r)[2],size) || size<=0 || size>64*1024*1024) return;
    // IMG reads include sector padding. A live override supplies its own file.
    std::vector<unsigned char> live;
    if (file) {
        auto* f=std::fopen(file,"rb");
        if (!f) return;
        live.resize(size);
        length=std::fread(live.data(),1,size,f);
        bool extra=std::fgetc(f)!=EOF;
        std::fclose(f);
        if (extra) return;
        bytes=live.data();
    }
    if (!bytes || length<size_t(size)) return;
    unsigned hash=2166136261u;
    for (int i=0;i<size;++i) hash=(hash^bytes[i])*16777619u;
    char tag[9];
    std::snprintf(tag,sizeof(tag),"%08x",hash);
    ok=(*r)[3]==tag;
}
inline bool Matches(const char* model)
{
    auto it=matched.find(model);
    return it!=matched.end() && it->second;
}

struct Cabin {
    std::string model, provider;
    float stepX,stepY,stepZ,seatX,seatY,rowPitch,seatZ,walkRate,speed,landing,clear,turnTime,
          turnLead,deckZ,riseTime,turnStart,turnSpan,side,forward,forwardStart,forwardSpan,
          descendStart,descendSpan,drop,exitStart,exitSpan,exitSide,exitForward,enterBlend,exitBlend,sitBlend;
    int doorMs, red,green,blue,alpha,opacity,holdMs;
    float exitTime;
    bool valid;
};
inline const Cabin& Bus()
{
    static const Cabin c=[] {
        Cabin v{};
        float* values[]={&v.stepX,&v.stepY,&v.stepZ,&v.seatX,&v.seatY,&v.rowPitch,&v.seatZ,
            &v.walkRate,&v.speed,&v.landing,&v.clear,&v.turnTime,&v.turnLead,&v.deckZ,&v.riseTime,
            &v.turnStart,&v.turnSpan,&v.side,&v.forward,&v.forwardStart,&v.forwardSpan,
            &v.descendStart,&v.descendSpan,&v.drop,&v.exitStart,&v.exitSpan,&v.exitSide,&v.exitForward,
            &v.enterBlend,&v.exitBlend,&v.sitBlend};
        for (const auto& row:ModData::Rows("vehicles")) {
            if (row.size()!=3+std::size(values)+8 || row[0]!="cabin") continue;
            v.model=row[1]; v.provider=row[2];
            size_t i=3;
            for (float* value:values)
                if (!ModData::Number(row[i++],*value) || *value < -1000 || *value > 1000) return Cabin{};
            if (!ModData::Integer(row[i++],v.doorMs) || v.doorMs<0 || v.doorMs>60000) return Cabin{};
            for (int* channel:{&v.red,&v.green,&v.blue,&v.alpha,&v.opacity})
                if (!ModData::Integer(row[i++],*channel) || *channel<0 || *channel>255) return Cabin{};
            if (!ModData::Integer(row[i++],v.holdMs) || v.holdMs<500 || v.holdMs>60000 ||
                !ModData::Number(row[i],v.exitTime) || v.exitTime<0 || v.exitTime>60) return Cabin{};
            v.valid=v.speed>0 && v.turnTime>0 && v.turnLead>=0 && v.riseTime>0 &&
                v.turnSpan>0 && v.forwardSpan>0 && v.descendSpan>0 && v.exitSpan>0;
            break;
        }
        return v;
    }();
    return c;
}
inline bool Boarding(const char* name)
{
    const auto& c=Bus();
    return c.valid && Same(name,c.model.c_str()) && Matches(name) &&
        CollectionFeatures::Component(c.provider.c_str(),false);
}
inline bool Lift(const char* name)
{
    static const auto* lift=[]()->const Row* {
        for (const auto& r:ModData::Rows("vehicles"))
            if (r.size()==3 && r[0]=="lift") return &r;
        return nullptr;
    }();
    return lift && Same(name,(*lift)[1].c_str()) && CollectionFeatures::Component((*lift)[2].c_str(),false);
}
struct Monitor {
    std::string name, provider, parent;
    float offset,width;
    int edge[3],core[3];
    bool valid;
};
inline const Monitor& Cannon()
{
    static const Monitor settings=[] {
        Monitor v{};
        for (const auto& r:ModData::Rows("vehicles")) {
            if (r.size()!=12 || r[0]!="monitor") continue;
            v.name=r[1]; v.provider=r[2]; v.parent=r[3];
            if (!ModData::Number(r[4],v.offset) || !ModData::Number(r[5],v.width) ||
                v.offset<0 || v.offset>100 || v.width<=0 || v.width>100) return Monitor{};
            for (int i=0;i<6;++i) {
                int& channel=i<3?v.edge[i]:v.core[i-3];
                if (!ModData::Integer(r[6+i],channel) || channel<0 || channel>255) return Monitor{};
            }
            v.valid=!v.parent.empty();
            break;
        }
        return v;
    }();
    return settings;
}
inline bool HasMonitor(const char* name)
{
    const auto& c=Cannon();
    return c.valid && Same(c.name.c_str(),name) && Matches(name) &&
        CollectionFeatures::Component(c.provider.c_str(),false);
}

struct Finish {
    std::string provider, reflection;
    float specular, coefficient, ambient, light, materialAmbient, diffuse, strength;
    int colour;
    bool valid, hasReflection;
};
inline const Finish& Paint()
{
    static const Finish settings=[] {
        Finish v{};
        for (const auto& r:ModData::Rows("vehicles")) {
            if (r.size()==5 && r[0]=="paint") {
                v.provider=r[1];
                v.valid=ModData::Number(r[2],v.specular) && ModData::Number(r[3],v.coefficient) &&
                    ModData::Number(r[4],v.ambient) && v.specular>=0 && v.coefficient>=0 && v.ambient>=0;
            } else if (r.size()==7 && r[0]=="reflection") {
                v.reflection=r[1];
                v.hasReflection=ModData::Integer(r[2],v.colour) && v.colour>=0 && v.colour<128 &&
                    ModData::Number(r[3],v.light) && ModData::Number(r[4],v.materialAmbient) &&
                    ModData::Number(r[5],v.diffuse) && ModData::Number(r[6],v.strength) &&
                    v.light>=0 && v.materialAmbient>=0 && v.diffuse>=0 && v.strength>=0;
            }
        }
        return v;
    }();
    return settings;
}
inline bool PaintEnabled()
{
    const auto& p=Paint();
    return p.valid && !CollectionFeatures::BetaVehicleLighting() && CollectionFeatures::Component(p.provider.c_str(),false);
}
inline bool Reflection(const char* name)
{
    const auto& p=Paint();
    return p.hasReflection && Same(p.reflection.c_str(),name) && Matches(name);
}
}
