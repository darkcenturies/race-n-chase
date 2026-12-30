#pragma once
#include "Re3ModApi.h"
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>
#include <cstddef>
#include <array>

namespace re3mod {
class Registry {
    struct Entry {std::string id; Re3ModCallbacks callbacks; uint64_t token; size_t nextService=0;};
    std::vector<Entry> entries;
    // Rendering asks for optional providers thousands of times per frame.
    // Index only providers, by legal ID length. Links are one-based indices,
    // never addresses into the vector or cached results from a plugin.
    std::array<size_t,64> services{};
    void IndexService(size_t index) {
        auto& e=entries[index];
        if(!e.callbacks.service)return;
        auto& head=services[e.id.size()];
        e.nextService=head;
        head=index+1;
    }
    uint64_t next = 1;
    bool dispatching = false, stopped = false;
    std::array<uint64_t,32> queries{};
    size_t queryDepth=0;
public:
    bool Contains(const std::string& id) const {
        return !stopped && std::any_of(entries.begin(),entries.end(),[&](const Entry& e){return e.id==id;});
    }
    uint32_t Attach(const char* id, const Re3ModCallbacks* callbacks, uint64_t* token) {
        if(dispatching || queryDepth || stopped)return RE3_MOD_BUSY;
        if(!id || !callbacks || !token || callbacks->size < offsetof(Re3ModCallbacks,service) ||
           callbacks->version != RE3_MOD_API_VERSION || !callbacks->event)return RE3_MOD_INVALID;
        std::string name;
        for(unsigned i=0; i<64; ++i){
            const char c=id[i];
            if(!c)break;
            if(!((c>='a' && c<='z') || (c>='0' && c<='9') || c=='-' || c=='_'))return RE3_MOD_INVALID;
            name+=c;
        }
        if(name.empty() || name.size()==64)return RE3_MOD_INVALID;
        if(std::any_of(entries.begin(),entries.end(),[&](const Entry& e){return e.id==name;}))return RE3_MOD_DUPLICATE;
        if(!next)return RE3_MOD_BUSY;
        const auto value=next;
        Re3ModCallbacks copy{sizeof(Re3ModCallbacks),callbacks->version,callbacks->event,callbacks->user,nullptr};
        if(callbacks->size>=sizeof(Re3ModCallbacks))copy.service=callbacks->service;
        entries.push_back({name,copy,value});
        IndexService(entries.size()-1);
        ++next; *token=value;
        return RE3_MOD_OK;
    }
    uint32_t Detach(uint64_t token) {
        if(dispatching || queryDepth)return RE3_MOD_BUSY;
        auto found=std::find_if(entries.begin(),entries.end(),[&](const Entry& e){return e.token==token;});
        if(found==entries.end())return RE3_MOD_NOT_FOUND;
        entries.erase(found);
        services.fill(0);
        for(size_t i=0;i<entries.size();i++)IndexService(i);
        return RE3_MOD_OK;
    }
    const void* Service(const char* id,uint32_t version){
        if(!id || stopped || queryDepth==queries.size())return nullptr;
        const std::string_view name(id);
        if(name.size()>=services.size())return nullptr;
        size_t slot=services[name.size()];
        while(slot && entries[slot-1].id!=name)slot=entries[slot-1].nextService;
        if(!slot)return nullptr;
        const auto* entry=&entries[slot-1];
        if(std::find(queries.begin(),queries.begin()+queryDepth,entry->token)!=queries.begin()+queryDepth)return nullptr;
        queries[queryDepth++]=entry->token;
        // Native operations invoked by a module can ask another adapter for
        // policy (for example LOD while capturing a shadow). Queries are read
        // only; provider lifetime remains protected by both dispatch guards.
        try{const auto result=entry->callbacks.service(entry->callbacks.user,version);--queryDepth;return result;}
        catch(...){--queryDepth;throw;}
    }
    bool Dispatch(uint32_t event) {
        if(dispatching || queryDepth || stopped)return false;
        dispatching=true;
        // Teardown follows reverse attachment order. Callbacks must not throw.
        try {
            if(event==RE3_MOD_HOST_SHUTDOWN || event==RE3_MOD_GAME_SHUTDOWN || event==RE3_MOD_RENDERER_SHUTDOWN){
                for(auto it=entries.rbegin();it!=entries.rend();++it)it->callbacks.event(it->callbacks.user,event);
            }else for(auto& entry:entries)entry.callbacks.event(entry.callbacks.user,event);
        }catch(...){dispatching=false;throw;}
        dispatching=false;
        if(event==RE3_MOD_HOST_SHUTDOWN){entries.clear();services.fill(0);stopped=true;}
        return true;
    }
};
}
