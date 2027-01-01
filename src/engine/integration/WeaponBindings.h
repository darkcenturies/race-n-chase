#pragma once
#include "ModData.h"
#include <array>


// Inventory IDs and animation extension counts are part of the native save
// and association formats. Content is supplied by the active installation.
namespace WeaponBindings {
struct Slot {
    std::string name, icon;
    int model, base, suppressed, ammo, street, cost;
};
struct IconView { int base; float pitch, yaw, elevation, roll, width, x, y; };
struct SoundAlias { int fire,reload; };
struct Shot {
    std::string sample;
    int volume,pitch,priority,frames,channel;
    float range;
};
struct Site { int id; float x,y,z; };
struct TrackRotation {
    std::string clip, bone;
    unsigned fingerprint;
    float x,y,z,w;
};
struct Clip { const char* target; const char* original; bool storyReward; };
struct Pose { int first, second, start, end, fire, alt, clearArm; };
struct ChargeSettings {
    int fuse, interval;
    float radius, contact, bend, height, length, spin, power, speed, lift, rise;
};
struct Carry {
    float x,y,z, facing,turn, reach,extension, side,forward,height,angle,blend;
};
struct Rotor {
    int body,count;
    std::array<float,3> pivot,axis;
    float speed,accel,brake;
};
struct Muzzle {
    float rear,side,shell,range,red,green,blue,first,middleOffset,middle,endOffset,end,smoke;
};
struct Spark {
    float side,lift,size;
    unsigned char red,green,blue;
    int lifetime;
};
struct Cord {
    float width;
    unsigned char red,green,blue,tipRed,tipGreen,tipBlue;
};
struct Settings {
    std::map<int,std::array<float,12>> grips;
    Carry carry{};
    Rotor rotor{};
    Muzzle muzzle{};
    std::vector<Spark> sparks;
    Cord cord{};
    std::map<int, SoundAlias> sounds;
    std::map<int, Shot> shots;
    std::map<int, Slot> slots;
    std::map<int, IconView> icons;
    std::map<int, int> models;
    std::map<int, Pose> poses;
    std::map<std::string,std::string,std::less<>> assets;
    std::vector<Site> sites;
    std::vector<Clip> clips;
    std::vector<TrackRotation> rotations;
    std::string poseOwner;
    ChargeSettings charge{};
    int from = -1, to = -1, pickupCue = -1;
    float crouchStart = 0, crouchEnd = 0;
};
inline Settings Read()
{
    using ModData::Integer;
    using ModData::Number;
    Settings data;
    auto word=[](const std::string& value) {
        return !value.empty() && value.size() < 32 &&
            value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") == std::string::npos;
    };
    for (const auto& r : ModData::Rows("weapons")) {
        int id;
        auto floats=[&](size_t i,std::initializer_list<float*> fields) {
            if (r.size()!=i+fields.size()) return false;
            for (float* v:fields)
                if (!Number(r[i++],*v) || std::abs(*v)>1000) return false;
            return true;
        };
        auto colour=[&](size_t i,std::initializer_list<unsigned char*> channels) {
            for (auto channel:channels) {
                int value;
                if (!Integer(r[i++],value) || unsigned(value)>255) return false;
                *channel=static_cast<unsigned char>(value);
            }
            return true;
        };
        if (r[0]=="grip") {
            std::array<float,12> m{};
            if (r.size()!=14 || !Integer(r[1],id) || !data.slots.count(id)) return {};
            for (size_t i=0;i<m.size();++i)
                if (!Number(r[i+2],m[i]) || std::abs(m[i])>10) return {};
            if (!data.grips.emplace(id,m).second) return {};
        } else if (r[0]=="carry") {
            auto& g=data.carry;
            if (g.turn || !floats(1,{&g.x,&g.y,&g.z,&g.facing,&g.turn,&g.reach,&g.extension,
                &g.side,&g.forward,&g.height,&g.angle,&g.blend}) || g.turn<=0 || g.extension<=0) return {};
        } else if (r[0]=="rotor") {
            auto& t=data.rotor;
            if (t.count || r.size()!=12 || !Integer(r[1],t.body) || !Integer(r[2],t.count) ||
                unsigned(t.body)>65535 || t.count<=0 || t.count>65535 ||
                !floats(3,{&t.pivot[0],&t.pivot[1],&t.pivot[2],&t.axis[0],&t.axis[1],&t.axis[2],
                    &t.speed,&t.accel,&t.brake}) || t.speed<0 || t.accel<0 || t.brake<0) return {};
            const auto& a=t.axis;
            if (std::abs(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]-1.f)>.001f) return {};
        } else if (r[0]=="muzzle") {
            auto& m=data.muzzle;
            if (m.range || !floats(1,{&m.rear,&m.side,&m.shell,&m.range,&m.red,&m.green,&m.blue,
                &m.first,&m.middleOffset,&m.middle,&m.endOffset,&m.end,&m.smoke}) ||
                m.range<=0 || m.shell<0 || m.first<0 || m.middle<0 || m.end<0) return {};
        } else if (r[0]=="spark") {
            Spark v{};
            if (data.sparks.size()>=16 || r.size()!=8 || !Number(r[1],v.side) || !Number(r[2],v.lift) ||
                !Number(r[3],v.size) || std::abs(v.side)>10 || std::abs(v.lift)>10 || v.size<=0 || v.size>10 ||
                !colour(4,{&v.red,&v.green,&v.blue}) || !Integer(r[7],v.lifetime) ||
                v.lifetime<=0 || v.lifetime>60000) return {};
            data.sparks.push_back(v);
        } else if (r[0]=="cord") {
            auto& c=data.cord;
            if (c.width || r.size()!=8 || !Number(r[1],c.width) || c.width<=0 || c.width>1 ||
                !colour(2,{&c.red,&c.green,&c.blue,&c.tipRed,&c.tipGreen,&c.tipBlue})) return {};
        } else if (r[0]=="weapon") {
            // Fixed save inventory and model ranges. Reserved slots must never be rebound.
            Slot s{};
            if (r.size()!=10 || !Integer(r[1],id) || id<23 || id>32 || id==25 || id==26 ||
                !word(r[2]) || !Integer(r[3],s.model) || s.model<5580 || s.model>5589 ||
                s.model==5582 || s.model==5583 || !word(r[4]) ||
                !Integer(r[5],s.base) || s.base<1 || s.base>11 ||
                !Integer(r[6],s.suppressed) || (s.suppressed!=0 && s.suppressed!=1) ||
                !Integer(r[7],s.ammo) || !Integer(r[8],s.street) || !Integer(r[9],s.cost) ||
                unsigned(s.ammo)>65535 || unsigned(s.street)>65535 || unsigned(s.cost)>65535) return {};
            s.name=r[2]; s.icon=r[4];
            if (!data.slots.emplace(id,s).second || !data.models.emplace(s.model,id).second) return {};
        } else if (r[0]=="sound") {
            SoundAlias alias{-1,-1};
            auto readAlias=[&](size_t i,int& value) {
                return r[i]=="-" || (Integer(r[i],value) && value>=1 && value<=11);
            };
            if (r.size()!=4 || !Integer(r[1],id) || !data.slots.count(id) ||
                !readAlias(2,alias.fire) || !readAlias(3,alias.reload) ||
                !data.sounds.emplace(id,alias).second) return {};
        } else if (r[0]=="shot") {
            Shot shot{};
            if (r.size()!=9 || !Integer(r[1],id) || !data.slots.count(id) || !word(r[2]) ||
                !Integer(r[3],shot.volume) || unsigned(shot.volume)>127 ||
                !Integer(r[4],shot.pitch) || shot.pitch<1 || shot.pitch>400 ||
                !Number(r[5],shot.range) || shot.range<=0 || shot.range>10000 ||
                !Integer(r[6],shot.priority) || unsigned(shot.priority)>255 ||
                !Integer(r[7],shot.frames) || unsigned(shot.frames)>255 ||
                !Integer(r[8],shot.channel) || shot.channel< -1 || shot.channel>255) return {};
            shot.sample=r[2];
            if (!data.shots.emplace(id,shot).second) return {};
        } else if (r[0]=="replace") {
            if (r.size()!=3 || data.to!=-1 || !Integer(r[1],data.from) || data.from!=6 ||
                !Integer(r[2],data.to)) return {};
        } else if (r[0]=="pickup-cue") {
            if (r.size()!=2 || data.pickupCue!=-1 || !Integer(r[1],data.pickupCue) ||
                unsigned(data.pickupCue)>11) return {};
        } else if (r[0]=="pickup") {
            Site site{};
            if (r.size()!=5 || data.sites.size()>=256 || !Integer(r[1],site.id) ||
                !Number(r[2],site.x) || !Number(r[3],site.y) || !Number(r[4],site.z) ||
                std::abs(site.x)>100000 || std::abs(site.y)>100000 || std::abs(site.z)>100000) return {};
            data.sites.push_back(site);
        } else if (r[0]=="clip") {
            if (r.size()!=4 || data.clips.size()>=8 || !word(r[1]) || !word(r[2]) ||
                (r[3]!="0" && r[3]!="1")) return {};
            for (const auto& c:data.clips) if (r[1]==c.target) return {};
            // ModData retains each source row for the lifetime of the process.
            data.clips.push_back({r[1].c_str(),r[2].c_str(),r[3]=="1"});
        } else if (r[0]=="pose") {
            Pose p{};
            if (r.size()!=9 || !Integer(r[1],id) || !Integer(r[2],p.first) || unsigned(p.first)>=8 ||
                !Integer(r[3],p.second) || p.second < -1 || p.second>=8 ||
                !Integer(r[4],p.start) || !Integer(r[5],p.end) || p.start<0 || p.end<=p.start || p.end>10000 ||
                !Integer(r[6],p.fire) || !Integer(r[7],p.alt) || unsigned(p.fire)>10000 || unsigned(p.alt)>10000 ||
                !Integer(r[8],p.clearArm) || unsigned(p.clearArm)>1 || !data.poses.emplace(id,p).second) return {};
        } else if (r[0]=="pose-owner") {
            if (r.size()!=2 || !data.poseOwner.empty() || r[1].empty() || r[1].size()>63 ||
                r[1].find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=std::string::npos) return {};
            data.poseOwner=r[1];
        } else if (r[0]=="track-rotation") {
            TrackRotation rotation{};
            if (r.size()!=8 || !word(r[1]) || !word(r[2]) || r[3].size()!=8 ||
                !floats(4,{&rotation.x,&rotation.y,&rotation.z,&rotation.w})) return {};
            const auto end=r[3].data()+r[3].size();
            const auto parsed=std::from_chars(r[3].data(),end,rotation.fingerprint,16);
            const float norm=rotation.x*rotation.x+rotation.y*rotation.y+rotation.z*rotation.z+rotation.w*rotation.w;
            if (parsed.ec!=std::errc{} || parsed.ptr!=end || std::abs(norm-1.f)>0.001f || data.rotations.size()>=256) return {};
            rotation.clip=r[1];
            rotation.bone=r[2];
            data.rotations.push_back(rotation);
        } else if (r[0]=="icon-view") {
            IconView icon{};
            if (r.size()!=10 || !Integer(r[1],id) || !Integer(r[2],icon.base) || unsigned(icon.base)>12 ||
                !Number(r[3],icon.pitch) || !Number(r[4],icon.yaw) || !Number(r[5],icon.elevation) ||
                !Number(r[6],icon.roll) || !Number(r[7],icon.width) || icon.width<=0 || icon.width>64 ||
                !Number(r[8],icon.x) || icon.x<0 || icon.x>64 || !Number(r[9],icon.y) || icon.y<0 || icon.y>64 ||
                !data.icons.emplace(id,icon).second) return {};
        } else if (r[0]=="asset") {
            if (r.size()!=3 || !word(r[1]) || r[2].empty() || r[2][0]=='/' ||
                r[2].find("..")!=std::string::npos ||
                r[2].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_./")!=std::string::npos ||
                !data.assets.emplace(r[1],r[2]).second) return {};
        } else if (r[0]=="crouch") {
            if (r.size()!=3 || !Number(r[1],data.crouchStart) || !Number(r[2],data.crouchEnd) ||
                data.crouchStart<0 || data.crouchEnd<=data.crouchStart || data.crouchEnd>10000) return {};
        } else if (r[0]=="charge") {
            auto& c=data.charge;
            if (r.size()!=13 || c.fuse || !Integer(r[1],c.fuse) || c.fuse<=0 || c.fuse>600000 ||
                !Number(r[2],c.radius) || c.radius<=0 || c.radius>1000 ||
                !Integer(r[3],c.interval) || c.interval<=0 || c.interval>600000) return {};
            size_t i=4;
            for (auto v:{&c.contact,&c.bend,&c.height,&c.length,&c.spin,&c.power,&c.speed,&c.lift,&c.rise})
                if (!Number(r[i++],*v) || std::abs(*v)>10) return {};
        } else return {};
    }
    if (data.to!=-1 && !data.slots.count(data.to)) return {};
    for (const auto& entry:data.icons) if (!data.slots.count(entry.first)) return {};
    for (auto& site:data.sites) if (!data.slots.count(site.id)) return {};
    for (auto& p:data.poses) if (!data.slots.count(p.first)) return {};
    if (data.clips.size()!=8) { data.clips.clear(); data.poses.clear(); }
    return data;
}
inline const Settings& Get()
{
    static const Settings data = Read();
    return data;
}
// Only bind extension associations after the actual ped bank has been
// assembled. A missing fallback in custom data must not break stock animations.
inline bool& ClipsBound()
{
    static bool bound=false;
    return bound;
}
inline const Slot* Lookup(int id)
{
    const auto& slots=Get().slots;
    auto it=slots.find(id);
    return it==slots.end() ? nullptr : &it->second;
}
inline const IconView* Icon(int weapon) {
    const auto& icons=Get().icons;
    auto it=icons.find(weapon);
    return it==icons.end() ? nullptr : &it->second;
}
inline const Shot* ShotFor(int id) {
    const auto& shots=Get().shots;
    auto it=shots.find(id);
    return it==shots.end() ? nullptr : &it->second;
}
inline int SoundSlot(int id, bool reload) {
    const auto& sounds=Get().sounds;
    auto it=sounds.find(id);
    if (it==sounds.end()) return id;
    const int alias=reload ? it->second.reload : it->second.fire;
    return alias<0 ? id : alias;
}
inline int Model(int id) {
    auto slot=Lookup(id);
    return slot ? slot->model : -1;
}
inline bool Matches(int model,int id) { return model>=0 && Model(id)==model; }
inline int Inventory(int model) {
    const auto& models=Get().models;
    auto it=models.find(model);
    return it==models.end() ? -1 : it->second;
}
inline int PickupCue(int model, int firstModel)
{
    if (Inventory(model)<0) return model-firstModel;
    return Get().pickupCue<0 ? 0 : Get().pickupCue;
}
inline const char* Asset(const char* role)
{
    const auto& assets=Get().assets;
    auto it=assets.find(role);
    return it==assets.end() ? nullptr : it->second.c_str();
}
}
