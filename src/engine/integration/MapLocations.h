#pragma once
#include <cmath>
#include <cstring>
#include <sstream>
#include "ModText.h"

namespace MapLocations {
struct Site {
    float x, y, z;
    template<class P> bool at(const P& p) const { return x == p.x && y == p.y && z == p.z; }
    template<class P> void place(P& p) const { p.x = x; p.y = y; p.z = z; }
};

struct Rule {
    std::vector<std::string> providers;
    bool active() const {
        for (const auto& id : providers)
            if (CollectionFeatures::Component(id.c_str(), false)) return true;
        return false;
    }
};
struct Relocation : Rule { Site from, to; };
struct Pickup : Relocation {
    std::vector<Site> previous;
    template<class P> bool matches(const P& p) const {
        if (from.at(p) || to.at(p)) return true;
        for (const auto& old : previous) if (old.at(p)) return true;
        return false;
    }
};
struct Generator : Relocation { int model; float heading, replacement; };
struct MissionSpawn : Relocation { int model; std::string mission; bool vehicle; };
struct Jump : Rule {
    unsigned id, dimensions;
    float start[6], camera[3], checkpoint[6];
};
struct Rules {
    std::vector<Pickup> pickups;
    std::vector<Generator> parking;
    std::vector<MissionSpawn> spawns;
    std::vector<Jump> jumps;
};

namespace Detail {
inline bool providers(std::string list, Rule& rule)
{
    size_t start = 0;
    for (;;) {
        const auto end = list.find(',', start);
        auto id = list.substr(start, end - start);
        if (id.empty() || id.size() > 96 || rule.providers.size() >= 16 ||
            id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != id.npos) return false;
        rule.providers.push_back(id);
        if (end == list.npos) return true;
        start = end + 1;
    }
}

template<class T>
inline bool number(std::istream& line, T& value)
{
    // Reject partial tokens (e.g. "1-2"), overflow, NaNs and infinities.
    if (!(line >> value) || !std::isfinite(value)) return false;
    const auto c = line.peek();
    return c == ' ' || c == '\t' || c == '\r' || c == std::char_traits<char>::eof();
}

inline bool site(std::istream& line, Site& p)
{
    return number(line,p.x) && number(line,p.y) && number(line,p.z) &&
           std::abs(p.x) <= 32768 && std::abs(p.y) <= 32768 && std::abs(p.z) <= 32768;
}

inline bool fields(std::istream& line, float* values, unsigned count, bool box)
{
    for (unsigned i = 0; i < count; ++i) {
        float& v = values[i];
        if (!number(line,v) || std::abs(v) > 32768 ||
            (box && i >= count/2 && v <= 0)) return false;
    }
    return true;
}

inline bool record(std::istream& line, Rules& rules)
{
    std::string kind, ids;
    if (!(line >> kind)) return true;
    if (!(line >> ids)) return false;
    if (kind == "pickup") {
        Pickup r{};
        if (!providers(ids,r) || !site(line,r.from) || !site(line,r.to) || r.from.at(r.to)) return false;
        // A save can contain any former destination. Every historical position
        // must continue to identify exactly one rule in either direction.
        while (!line.eof() && (line >> std::ws) && !line.eof()) {
            Site old{};
            if (!site(line,old) || r.matches(old)) return false;
            r.previous.push_back(old);
        }
        for (const auto& p : rules.pickups) {
            if (p.matches(r.from) || p.matches(r.to)) return false;
            for (const auto& old : r.previous) if (p.matches(old)) return false;
        }
        rules.pickups.push_back(r);
    } else if (kind == "jump") {
        Jump r{};
        int id, dimensions;
        if (!providers(ids,r) || !number(line,id) || id < 1 || id > 65535 ||
            !number(line,dimensions) || (dimensions != 2 && dimensions != 3)) return false;
        for (const auto& j : rules.jumps) if (j.id == unsigned(id)) return false;
        r.id = unsigned(id);
        r.dimensions = unsigned(dimensions);
        if (!fields(line,r.start,2*r.dimensions,true) || !fields(line,r.camera,3,false) ||
            !fields(line,r.checkpoint,2*r.dimensions,true)) return false;
        rules.jumps.push_back(r);
    } else if (kind == "parking") {
        Generator r{};
        if (!providers(ids,r) || !number(line,r.model) || r.model < 0 || r.model > 32767 ||
            !site(line,r.from) || !number(line,r.heading) || std::abs(r.heading) > 360 ||
            !site(line,r.to) || !number(line,r.replacement) || std::abs(r.replacement) > 360) return false;
        for (const auto& g : rules.parking)
            if (g.model == r.model && g.from.at(r.from) && g.heading == r.heading) return false;
        rules.parking.push_back(r);
    } else if (kind == "actor" || kind == "vehicle") {
        MissionSpawn r{};
        r.vehicle = kind == "vehicle";
        if (!providers(ids,r) || !number(line,r.model) || r.model < 0 || r.model > 32767 ||
            !(line >> r.mission) || r.mission.size() > 8 ||
            r.mission.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != r.mission.npos ||
            !site(line,r.from) || !site(line,r.to)) return false;
        for (const auto& s : rules.spawns)
            if (s.vehicle == r.vehicle && s.model == r.model && s.mission == r.mission && s.from.at(r.from)) return false;
        rules.spawns.push_back(r);
    } else return false;
    std::string extra;
    return !(line >> extra);
}

inline Rules parse(const std::string& data)
{
    Rules result;
    std::istringstream input(data);
    std::string row;
    while (std::getline(input,row)) {
        if (row.size() > 1024 || row.find('\0') != row.npos) return {};
        std::istringstream line(row.substr(0,row.find('#')));
        line.imbue(std::locale::classic());
        if (!record(line,result)) return {};
    }
    return result;
}

}

// Cache content only. Live map changes must still resolve the current providers.
inline const Rules& current()
{
    static const Rules empty;
    if (!CollectionFeatures::SessionPolicy("LocationRules")) return empty;
    static const Rules rules = Detail::parse(ModText::Read("GTA_COLLECTION_LOCATIONS", 65536));
    return rules;
}

template<class P> bool Move(P& p)
{
    for (const auto& r : current().pickups) {
        if (!r.matches(p)) continue;
        const auto& dest = r.active() ? r.to : r.from;
        if (dest.at(p)) return false;
        dest.place(p);
        return true;
    }
    return false;
}

template<class P> bool Parking(P& p, float& angle, int model)
{
    for (const auto& r : current().parking)
        if (r.model == model && r.from.at(p) && r.heading == angle && r.active()) {
            r.to.place(p);
            angle = r.replacement;
            return true;
        }
    return false;
}

template<class P> bool Spawn(const char* mission, P& p, bool vehicle, int model)
{
    if (!mission) return false;
    for (const auto& r : current().spawns)
        if (r.model == model && r.vehicle == vehicle && r.from.at(p) &&
            !std::strncmp(mission,r.mission.c_str(),8) && r.active()) {
            r.to.place(p);
            return true;
        }
    return false;
}
}
