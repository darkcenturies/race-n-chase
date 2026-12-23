#pragma once
#include "Re3ModApi.h"
#include "TextService.h"
#include <map>
#include <string>
#include <vector>
#include <memory>
#include <cctype>
#include <stdexcept>

// Compiled into the pinned std.text plugin. Reuse its FXT parser without the
// retail injector manager: that manager patches an x86 CText address on add().
class Re3NativeTextBridge {
    struct Parsed {
        using hash_type=uint32_t;
        std::map<std::string,std::string> values;
        void add(const char* key,const char* value,uint32_t){values[Key(key)]=value;}
    };
    using Table=std::map<std::string,const uint16_t*>;
    std::map<const modloader::file*,Table> tables;
    std::map<std::string,std::unique_ptr<std::vector<uint16_t>>> strings;
    size_t stringBytes=0;
    const Re3ModApi* host=nullptr;
    uint64_t token=0;
    Re3TextService service{sizeof(Re3TextService),1,this,Lookup};
    static std::string Key(const char* key){
        std::string result;
        if(key)for(unsigned i=0;i<7 && key[i];++i)result+=char(std::toupper(static_cast<unsigned char>(key[i])));
        return result;
    }
    static void Event(void*,uint32_t){}
    static const void* Service(void* self,uint32_t version){return version==1?&static_cast<Re3NativeTextBridge*>(self)->service:nullptr;}
    static const uint16_t* Lookup(void* self,const char* key){
        try{return static_cast<Re3NativeTextBridge*>(self)->Find(key);}catch(...){return nullptr;}
    }
    const uint16_t* Find(const char* key) const {
        const auto normal=Key(key);const modloader::file* winner=nullptr;const uint16_t* result=nullptr;
        for(const auto& table:tables){
            const auto value=table.second.find(normal);if(value==table.second.end())continue;
            const auto* file=table.first;
            if(!winner || file->parent->priority>winner->parent->priority ||
               (file->parent->priority==winner->parent->priority && std::string(file->filepath())>winner->filepath())){
                winner=file;result=value->second;
            }
        }
        return result;
    }
    const uint16_t* Intern(const std::string& text){
        const auto old=strings.find(text);if(old!=strings.end())return old->second->data();
        const auto bytes=(text.size()+1)*sizeof(uint16_t);
        if(bytes>16*1024*1024-stringBytes)throw std::runtime_error("Native FXT string pool exhausted.");
        auto value=std::unique_ptr<std::vector<uint16_t>>(new std::vector<uint16_t>);
        value->reserve(text.size()+1);for(unsigned char c:text)value->push_back(c);value->push_back(0);
        const auto* result=value->data();strings.emplace(text,std::move(value));stringBytes+=bytes;return result;
    }
public:
    bool Start(){
        const auto get=reinterpret_cast<Re3GetModApiFn>(GetProcAddress(GetModuleHandleW(nullptr),"Re3GetModApi"));
        host=get?get(1):nullptr;
        if(!host || host->size<sizeof(*host) || !host->attach || !host->detach)return false;
        const Re3ModCallbacks callbacks{sizeof(callbacks),1,Event,this,Service};
        return host->attach("modloader-text",&callbacks,&token)==RE3_MOD_OK;
    }
    bool Stop(){
        if(host && token){const auto status=host->detach(token);if(status!=RE3_MOD_OK && status!=RE3_MOD_NOT_FOUND)return false;}
        host=nullptr;token=0;tables.clear();strings.clear();stringBytes=0;return true;
    }
    bool Install(const modloader::file& file){
        if(!file.parent || file.size>1024*1024)return false;
        try{
            Parsed parsed;if(!injector::ParseFXT(parsed,file.fullpath().c_str(),0))return false;
            Table values;for(const auto& item:parsed.values)if(!item.first.empty())values.emplace(item.first,Intern(item.second));
            tables[&file]=std::move(values);return true;
        }catch(...){return false;}
    }
    bool Uninstall(const modloader::file& file){tables.erase(&file);return true;}
};
