#pragma once
#include "ModData.h"

#include <cstdlib>
#include <cstring>


#ifdef INTEGRATED_BETA
#include <atomic>
#include <map>
#include <string>
#include <string_view>
#include <unordered_set>
#endif

namespace CollectionFeatures {
inline bool ReadFlag(const char* key)
{
    const char* value = std::getenv(key);
    return value && value[0] == '1' && value[1] == '\0';
}

#ifdef INTEGRATED_BETA
// The profile composer and live menu publish to the CRT on the game
// thread. Never retain getenv pointers or cache the running script state.
inline std::atomic<unsigned> profileRevision{1};
inline void InvalidateProfile() { ++profileRevision; }

struct ProfileSnapshot {
    unsigned revision = 0;
    bool configured = false;
    std::string active;
    std::unordered_set<std::string_view> components;
    std::map<std::string, bool, std::less<>> flags;
};

inline ProfileSnapshot& CurrentProfile()
{
    static thread_local ProfileSnapshot state;
    const unsigned revision = profileRevision.load();
    if (state.revision != revision) {
        const char* active = std::getenv("GTA_COLLECTION_ACTIVE");
        // Index complete |id| tokens once per publication. Views are owned
        // by this thread's stable snapshot, never by the CRT.
        state.components.clear();
        state.active = active ? active : "";
        const std::string_view list(state.active);
        for (auto start = list.find('|'); start != list.npos; ) {
            const auto end = list.find('|', start + 1);
            if (end == list.npos) break;
            if (end > start + 1) state.components.emplace(list.substr(start + 1, end - start - 1));
            start = end;
        }
        state.configured = ReadFlag("GTA_COLLECTION_COMPONENTS");
        state.flags.clear();
        state.revision = revision;
    }
    return state;
}
#endif

inline bool Enabled(const char* key)
{
#ifdef INTEGRATED_BETA
    if (!std::strncmp(key, "GTA_COLLECTION_", 15)) {
        auto& flags = CurrentProfile().flags;
        const auto found = flags.find(key);
        if (found != flags.end()) return found->second;
        return flags.emplace(key, ReadFlag(key)).first->second;
    }
#endif
    return ReadFlag(key);
}

inline bool Component(const char* id, bool legacy)
{
    if (!id || !*id) return false;
#ifdef INTEGRATED_BETA
    const auto& state = CurrentProfile();
    if (!state.configured) return legacy;
    return !state.components.empty() && state.components.count(id) != 0;
#else
    static const bool configured = Enabled("GTA_COLLECTION_COMPONENTS");
    if (!configured) return legacy;
    const char* active = std::getenv("GTA_COLLECTION_ACTIVE");
    if (!active) return false;
    const size_t size = std::strlen(id);
    for (const char* p = active; (p = std::strstr(p, id)) != nullptr; ++p)
        if (p > active && p[-1] == '|' && p[size] == '|') return true;
    return false;
#endif
}

// Bind engine roles to the component IDs supplied by this installation.
// Only bindings are immutable. The live menu can change active IDs at any time.
struct Binding {
    std::string owner;
    std::string legacy;
};

inline const Binding* BindingFor(const char* role)
{
    using Registry = std::map<std::string, Binding, std::less<>>;
    static const Registry bindings = [] {
        Registry result;
        auto token = [](const std::string& value) {
            return !value.empty() && value.size() <= 128 &&
                value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") == std::string::npos;
        };
        for (const auto& row : ModData::Rows("features")) {
            if (row[0] != "component") continue;
            if (row.size() != 4 ||
                !token(row[1]) || !token(row[2]) || !token(row[3])) return Registry{};
            if (!result.emplace(row[1], Binding{row[2], row[3]}).second) return Registry{};
        }
        return result;
    }();
    if (!role || !*role) return nullptr;
    auto it = bindings.find(role);
    return it == bindings.end() ? nullptr : &it->second;
}

inline const char* FeatureOwner(const char* role)
{
    auto binding = BindingFor(role);
    return binding ? binding->owner.c_str() : "";
}
}
