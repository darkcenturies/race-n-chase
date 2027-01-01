#pragma once
#include "ModText.h"
#include <charconv>
#include <cmath>
#include <map>
#include <mutex>

namespace ModData {
using Table = std::vector<std::vector<std::string>>;
inline const Table& Rows(const std::string& id)
{
    static std::mutex guard;
    std::lock_guard<std::mutex> lock(guard);
    static std::map<std::string,Table> cache;
    auto entry = cache.try_emplace(id);
    Table& table = entry.first->second;
    if (!entry.second) return table;
    auto data = ModText::Read(("GTA_COLLECTION_TABLE_" + id).c_str(), 2*1024*1024);
    if (data.find('\0') != std::string::npos) return table;
    for (size_t pos = 0; pos < data.size();) {
        auto end = data.find('\n', pos);
        auto line = data.substr(pos, end-pos);
        pos = end == std::string::npos ? data.size() : end+1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() == '#') continue;
        auto& row = table.emplace_back();
        for (size_t start = 0;;) {
            auto tab = line.find('\t', start);
            row.emplace_back(line.substr(start, tab-start));
            if (tab == std::string::npos) break;
            start = tab+1;
        }
    }
    return table;
}
// A pack may bind components to existing module ABIs, never supply a library path.
inline const Table& NativeModules()
{
    static const Table bindings = [] {
        Table result;
        std::map<std::string,bool> names;
        for(const auto& row : Rows("resources")) {
            if(row[0]!="native-module" || row.size()!=3 || row[1].empty() || row[2].empty() ||
               row[1].size()>64 || row[2].size()>128 ||
               row[1].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=std::string::npos ||
               row[2].find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=std::string::npos ||
               !names.emplace(row[1],true).second) continue;
            result.push_back(row);
        }
        return result;
    }();
    return bindings;
}
inline const std::string& Caption(const char* key)
{
    static const auto captions=[] {
        std::map<std::string,std::string,std::less<>> labels;
        for(const auto& row : Rows("groups"))
            if(row.size()==3 && row[0]=="caption" && !row[2].empty() && row[2].size()<128 &&
               row[2].find_first_of("\r\n~")==std::string::npos) labels.emplace(row[1],row[2]);
        return labels;
    }();
    static const std::string empty;
    const auto it=captions.find(key);
    return it==captions.end()?empty:it->second;
}
inline const char* NativeOwner(const char* stem)
{
    for(const auto& row : NativeModules()) if(row[1]==stem) return row[2].c_str();
    return "";
}
inline const std::string& ResourceBinding(const char* key)
{
    static const std::string missing;
    for(const auto& row: Rows("resources"))
        if(row.size()==3 && row[0]=="binding" && row[1]==key && !row[2].empty() &&
           row[2].find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")==std::string::npos)
            return row[2];
    return missing;
}
inline const char* DefaultLabel()
{
    for (const auto& row : Rows("outfits"))
        if (row.size()==2 && row[0]=="default-label" && !row[1].empty() && row[1].size()<=95)
            return row[1].c_str();
    return "";
}
// Bare asset names only. The reader chooses the search root and file format.
inline const char* AssetName(const char* key)
{
    static const auto assets=[] {
        std::map<std::string,std::string,std::less<>> result;
        for(const auto& row : Rows("features"))
            if(row.size()==3 && row[0]=="asset" && !row[2].empty() && row[2].size()<=63 &&
               row[2].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==std::string::npos)
                result.emplace(row[1],row[2]);
        return result;
    }();
    const auto it=assets.find(key);
    return it==assets.end() ? "" : it->second.c_str();
}
// Only identifiers may be used for live resource subdirectories.
inline const std::string& MenuOwner(const std::string& role)
{
    static const auto owners = [] {
        std::map<std::string,std::string> result;
        for (const auto& row : Rows("groups")) {
            if (row.size()!=3 || row[0]!="operation" || row[2].empty() ||
                row[2].find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=std::string::npos) continue;
            result.emplace(row[1],row[2]);
        }
        return result;
    }();
    static const std::string missing;
    const auto it=owners.find(role);
    return it==owners.end() ? missing : it->second;
}
inline const std::string& MenuOperation(const std::string& id)
{
    static const std::string missing;
    if (!id.empty())
        for (const auto& r : Rows("groups"))
            if (r.size()==3 && r[0]=="operation" && r[2]==id && MenuOwner(r[1])==id) return r[1];
    return missing;
}
// Variant paths are retained by several native readers after the menu closes.
inline const char* LivePath(const std::string& role, const std::string& file, bool parent=false)
{
    const auto& id=MenuOwner(role);
    if(id.empty()) return nullptr;
    static std::mutex guard;
    static std::map<std::string,std::string> paths;
    const auto key=(parent ? "../collection-live/" : "collection-live/")+id+"/"+file;
    std::lock_guard<std::mutex> lock(guard);
    return paths.emplace(key,key).first->second.c_str();
}
template<class T> inline bool Parse(const std::string& s, T& out)
{
    T value{};
    auto end = s.data()+s.size();
    auto result = std::from_chars(s.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value)) return false;
    out = value;
    return true;
}
inline bool Number(const std::string& s, float& out) { return Parse(s,out); }
inline bool Integer(const std::string& s, int& out) { return Parse(s,out); }
// A style is atomic. Reject incomplete geometry or colour instead of
// drawing a mixture of an override and an unrelated stock layout.
struct HudStyle {
    float x{}, y{}, sx{}, sy{}, extra{};
    int r{}, g{}, b{};
    bool valid{};
    template<class Colour> Colour ink(Colour original) const {
        if (valid) { original.r=r; original.g=g; original.b=b; }
        return original;
    }
};
inline const HudStyle& Hud(const char* role)
{
    static const auto styles=[] {
        std::map<std::string,HudStyle,std::less<>> result;
        for (const char* table : {"interface", "features"}) {
            for (const auto& row : Rows(table)) {
                if (row.size()<2 || row[0]!="hud-style" || row[1].empty()) continue;
                auto entry=result.try_emplace(row[1]);
                auto& v=entry.first->second;
                if (!entry.second) { v.valid=false; continue; }
                if (row.size()!=5 && row.size()!=10) continue;
                if (!Integer(row[2],v.r) || !Integer(row[3],v.g) || !Integer(row[4],v.b) ||
                    unsigned(v.r)>255 || unsigned(v.g)>255 || unsigned(v.b)>255) continue;
                if (row.size()==10 && (!Number(row[5],v.x) || !Number(row[6],v.y) ||
                    !Number(row[7],v.sx) || !Number(row[8],v.sy) || !Number(row[9],v.extra) ||
                    v.x<0 || v.x>640 || v.y<0 || v.y>480 || v.sx<=0 || v.sx>4 ||
                    v.sy<=0 || v.sy>4 || v.extra<0 || v.extra>4)) continue;
                v.valid=true;
            }
        }
        return result;
    }();
    static const HudStyle missing{};
    const auto it=styles.find(role);
    return it==styles.end() ? missing : it->second;
}
inline unsigned InterfaceDelay(const char* role)
{
    unsigned result=0;
    for (const auto& row : Rows("interface")) {
        if (row.size()<2 || row[0]!="duration" || row[1]!=role) continue;
        int ms;
        if (result || row.size()!=3 || !Integer(row[2],ms) || ms<1 || ms>10000) return 0;
        result=unsigned(ms);
    }
    return result;
}
struct HudTextMetrics {
    float minScale{};
    int rowAlpha{}, shadow{};
    bool valid{};
};
inline const HudTextMetrics& InterfaceText()
{
    static const auto metrics=[] {
        HudTextMetrics m;
        for (const auto& row : Rows("interface")) {
            if (row[0]!="text-metrics") continue;
            if (m.valid || row.size()!=4 || !Number(row[1],m.minScale) ||
                m.minScale<=0 || m.minScale>4 || !Integer(row[2],m.rowAlpha) ||
                unsigned(m.rowAlpha)>255 || !Integer(row[3],m.shadow) ||
                unsigned(m.shadow)>8) return HudTextMetrics{};
            m.valid=true;
        }
        return m;
    }();
    return metrics;
}
}
