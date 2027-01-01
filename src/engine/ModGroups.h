#pragma once
#include "ModText.h"
#include <map>
#include <sstream>

namespace ModGroups {
// The frontend reserves eleven group callbacks and one Back row.
constexpr size_t Capacity = 11;
struct Group { std::string title; bool single; };
struct Member { int group; std::string label; };
struct Catalog {
    std::string title, status;
    std::vector<Group> groups;
    std::map<std::string, Member> members;
    int custom = -1;
    std::string Count(int enabled, int total) const {
        std::string text = status;
        text.replace(text.find("{enabled}"), 9, std::to_string(enabled));
        text.replace(text.find("{total}"), 7, std::to_string(total));
        return text;
    }
};

inline Catalog Parse(const std::string& data)
{
    Catalog result;
    std::istringstream input(data);
    std::string row;
    int pack = -1;
    bool needsMember = false;
    while (std::getline(input, row)) {
        if (!row.empty() && row.back() == '\r') row.pop_back();
        if (row.empty() || row.front() == '#') continue;
        const auto first = row.find('\t'), last = row.rfind('\t');
        if (first == row.npos) return {};
        const auto kind = row.substr(0, first), label = row.substr(last+1);
        if (label.size() > 48 || label.find_first_not_of(' ') == label.npos) return {};
        for (unsigned char c : label) if (c < 32 || c >= 126) return {};
        if (kind == "title" || kind == "status") {
            auto& field = kind == "title" ? result.title : result.status;
            if (first != last || !field.empty()) return {};
            field = label;
            continue;
        }
        if (kind != "mod") {
            if (needsMember || result.groups.size() >= Capacity) return {};
            pack = int(result.groups.size());
            result.groups.push_back({label, kind == "single"});
            if (kind == "pack" || kind == "custom") {
                if (first != last) return {};
                if (kind == "custom") {
                    if (result.custom >= 0) return {};
                    result.custom = pack;
                    pack = -1;
                } else needsMember = true;
                continue;
            }
            if (kind != "single") return {};
        }
        if (first == last || pack < 0) return {};
        const auto id = row.substr(first+1, last-first-1);
        if (id.empty() || id.size() > 96 ||
            id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != id.npos ||
            !result.members.emplace(id, Member{pack,label}).second) return {};
        if (kind == "single") pack = -1;
        needsMember = false;
    }
    if (needsMember || result.custom < 0 || result.members.empty()) return {};
    if (result.title.empty()) return {};
    for (auto token : {"{enabled}", "{total}"})
        if (result.status.find(token) == result.status.npos ||
            result.status.find(token) != result.status.rfind(token)) return {};
    return result;
}
}
