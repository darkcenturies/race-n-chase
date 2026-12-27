#pragma once

#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace re3mod {
struct CollectionMod {
    std::string id;
    std::string name;
    bool enabled;
    bool applied = enabled;
    unsigned mask = 0;
    std::string needs;
    int priority = 50;
    int initialPriority = 50;
};
struct CollectionProfile {
    std::wstring root;
    std::vector<CollectionMod> mods;
    int edition = -1;

    const CollectionMod* Missing(const CollectionMod& mod) const
    {
        if (mod.needs.empty()) return nullptr;
        std::vector<const CollectionMod*> queue{&mod};
        for (size_t i = 0; i < queue.size(); ++i) {
            std::istringstream requirements(queue[i]->needs);
            std::string id;
            while (std::getline(requirements, id, ',')) {
                const auto need = std::find_if(mods.begin(), mods.end(), [&](const auto& m){ return m.id == id; });
                if (need == mods.end()) continue;
                if (!need->enabled) return &*need;
                if (!need->needs.empty() && std::find(queue.begin(), queue.end(), &*need) == queue.end())
                    queue.push_back(&*need);
            }
        }
        return nullptr;
    }

    bool Read(const wchar_t* directory)
    {
        std::ifstream input((std::wstring(directory) + L"/collection-mod-catalog.txt").c_str());
        if (!input) return false;
        root = directory;
        std::string text;
        while (std::getline(input, text)) {
            if (!text.empty() && text.back() == '\r') text.pop_back();
            std::istringstream row(text);
            std::string type, id, enabled, name;
            std::getline(row, type, '\t');
            std::getline(row, id, '\t');
            if (type == "edition") std::istringstream(id) >> edition;
            if (type == "priority" && !mods.empty() && id == mods.back().id) {
                int value;
                if (!(row >> value) || value < 0 || value > 100) return false;
                mods.back().initialPriority = mods.back().priority = value;
            }
            if (type == "info" && !mods.empty() && id == mods.back().id) {
                if (std::getline(row, enabled, '\t')) std::istringstream(enabled) >> mods.back().mask;
                std::getline(row, mods.back().needs);
            }
            if (type == "mod" && std::getline(row, enabled, '\t') && std::getline(row, name))
                mods.push_back({id, name, enabled == "1"});
        }
        return true;
    }

    bool Write() const
    {
        std::ofstream output((root + L"/collection-mod-changes.txt").c_str(), std::ios::trunc);
        for (const auto& mod : mods) {
            if (mod.enabled) output << mod.id << '\n';
            if (mod.initialPriority != mod.priority)
                output << "# priority\t" << mod.id << '\t' << mod.priority << '\n';
        }
        output << "# complete\n";
        output.close();
        return bool(output);
    }
};
}
