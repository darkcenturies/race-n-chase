#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <map>
#include <set>
#include <string>

namespace MasksModelTraits {
enum Trait { Door, Tree, Banner, Glass };

inline std::string Lower(std::string name)
{
    std::transform(name.begin(), name.end(), name.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return name;
}

inline std::array<std::set<int>, 4>& Registered()
{
    static std::array<std::set<int>, 4> traits;
    return traits;
}

inline const std::map<std::string, Trait>& Input()
{
    static const auto definitions = [] {
        std::map<std::string, Trait> result;
        std::ifstream file("data/modeltraits.dat");
        const std::map<std::string, Trait> sections = {
            {"door", Door}, {"tree", Tree}, {"banner", Banner}, {"glass", Glass}
        };
        auto section = sections.end();
        std::string line;
        while (std::getline(file, line)) {
            line = line.substr(0, line.find('#'));
            const auto first = line.find_first_not_of(" \t\r");
            if (first == std::string::npos)
                continue;
            line = Lower(line.substr(first, line.find_last_not_of(" \t\r") - first + 1));
            const auto heading = sections.find(line);
            if (heading != sections.end())
                section = heading;
            else if (line == "end")
                section = sections.end();
            else if (section != sections.end())
                result[line] = section->second;
        }
        return result;
    }();
    return definitions;
}

inline void Reset()
{
    for (auto& matches : Registered())
        matches.clear();
}

inline void Match(const char* name, int id)
{
    const auto& definitions = Input();
    const auto found = definitions.find(Lower(name));
    if (found != definitions.end())
        Registered()[found->second].insert(id);
}

inline bool Has(Trait trait, int id)
{
    return Registered()[trait].count(id) != 0;
}
}
