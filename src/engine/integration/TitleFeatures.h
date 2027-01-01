#pragma once
#include "ModData.h"

#include <cstdlib>
#include <cctype>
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

inline bool Component(const char* id, bool)
{
    if (!id || !*id) return false;
#ifdef INTEGRATED_BETA
    const auto& state = CurrentProfile();
    if (!state.configured) return false;
    return !state.components.empty() && state.components.count(id) != 0;
#else
    static const bool configured = Enabled("GTA_COLLECTION_COMPONENTS");
    if (!configured) return false;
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
            if (row.size() != 3 ||
                !token(row[1]) || !token(row[2])) return Registry{};
            if (!result.emplace(row[1], Binding{row[2]}).second) return Registry{};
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

// Resolve the selection when a feature is used. A pending script swap can
// leave the running layout different from the one selected in the menu.
inline bool IiiBeta();
inline bool BetaStory();
inline bool SessionPolicy(const char* role)
{
    enum : unsigned { Demo=1, Story=2, Linked=4, Opening=8, Alternate=16 };
    using Rules = std::map<std::string,unsigned,std::less<>>;
    static const Rules rules = [] {
        Rules result;
        for (const auto& row : ModData::Rows("features")) {
            if (row[0]!="session" || row.size()!=3 || row[1].empty()) continue;
            const auto& source=row[2];
            const unsigned bit=source=="demo" ? Demo : source=="story" ? Story :
                source=="linked" ? Linked : source=="opening" ? Opening : source=="alternate" ? Alternate : 0;
            if (bit) result[row[1]] |= bit;
        }
        return result;
    }();
    const auto it=rules.find(role);
    if (it==rules.end()) return false;
    const auto mask=it->second;
    return ((mask & Linked) && Enabled("GTA_COLLECTION_LINKED_PROFILE")) ||
           ((mask & Opening) && Enabled("GTA_COLLECTION_OPENING_SESSION")) ||
           ((mask & Alternate) && Enabled("GTA_COLLECTION_ALTERNATE_SESSION")) ||
           ((mask & Story) && BetaStory()) || ((mask & Demo) && IiiBeta());
}

inline int ExtraDirectoryCapacity(int base)
{
    if (!SessionPolicy("ExtendedDirectory")) return base;
    for (const auto& row : ModData::Rows("features")) {
        int count;
        if (row.size()==2 && row[0]=="directory-capacity" && ModData::Integer(row[1],count) &&
            count>base && count<=65535) return count;
    }
    return base;
}

inline const char* PlayerOutfit(const char* name);
inline bool MatchesLabel(const std::string& value,const char* label,size_t capacity)
{
    if (!label || value.empty() || value.size()>capacity) return false;
    for (size_t i=0;i<value.size();++i)
        if (!label[i] || std::tolower(static_cast<unsigned char>(value[i]))!=
                         std::tolower(static_cast<unsigned char>(label[i]))) return false;
    return value.size()==capacity || label[value.size()]==0;
}

inline bool ScenePolicy(const char* role,const char* scene)
{
    for (const auto& row:ModData::Rows("features"))
        if (row.size()==3 && row[0]=="scene" && row[1]==role && MatchesLabel(row[2],scene,32)) return true;
    return false;
}

inline bool SelectPlayerSkin(const char* model)
{
    for (const auto& row:ModData::Rows("outfits"))
        if (row.size()==4 && row[0]=="dress" && MatchesLabel(row[1],model,32))
            return row[2]=="always" || (row[2]=="scripted" && SessionPolicy("ScriptedBodies"));
    return false;
}

// A null result keeps the game model. An empty key reapplies the user selection.
// The returned pointer is backed by the immutable table across the two VM calls.
inline const char* ScriptOutfit(const char* name,size_t capacity)
{
    if (SessionPolicy("ScriptedBodies")) return nullptr;
    for (const auto& row:ModData::Rows("outfits")) {
        if (row.size()!=4 || row[0]!="dress" || !MatchesLabel(row[1],name,capacity)) continue;
        if (row[3]=="@selected" || !MatchesLabel(row[1],PlayerOutfit(row[1].c_str()),capacity)) return "";
        if (row[3].size()>2 && row[3].size()<=31 && row[3].compare(0,2,"$$")==0 &&
            row[3].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-",2)==std::string::npos)
            return row[3].c_str();
    }
    return nullptr;
}

}
