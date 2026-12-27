#pragma once
#include "Re3ModApi.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <filesystem>
#include <exception>
#include <cstddef>

namespace re3mod {
class ModuleLibrary {
    HMODULE library=nullptr;
    const Re3ModApi* api=nullptr;
    const Re3ModuleDefinition* definition=nullptr;
    void* user=nullptr;
    uint64_t token=0;
public:
    ModuleLibrary()=default;
    ModuleLibrary(const ModuleLibrary&)=delete;
    ModuleLibrary& operator=(const ModuleLibrary&)=delete;
    ~ModuleLibrary(){Unload();}
    // ExitProcess has already begun DLL teardown. Module CRT state or native
    // engine pools may be gone: abandon borrowed pointers without callbacks or
    // FreeLibrary under the loader lock. Normal shutdown still calls Unload.
    void AbandonAtProcessExit() noexcept {
        library=nullptr;api=nullptr;definition=nullptr;user=nullptr;token=0;
    }
    uint32_t Load(const Re3ModApi* host,const std::filesystem::path& file,const std::filesystem::path& directory){
        if(library || !host || host->version!=RE3_MOD_API_VERSION || host->size<sizeof(Re3ModApi) || !host->attach || !host->detach)return RE3_MOD_INVALID;
        const auto path=std::filesystem::absolute(file);
        auto normalized=std::filesystem::absolute(directory).lexically_normal();
        // Mod Loader's pos_filedir includes the final separator. Give every
        // module the same directory form, including direct loads in tests.
        while(normalized.has_relative_path() && normalized.filename().empty())normalized=normalized.parent_path();
        const auto root=normalized.u8string();
        library=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if(!library)return RE3_MOD_INVALID;
        const auto query=reinterpret_cast<Re3QueryModuleFn>(GetProcAddress(library,"Re3QueryModule"));
        try{definition=query?query(RE3_MOD_API_VERSION):nullptr;}catch(...){std::terminate();}
        if(!definition || definition->size<offsetof(Re3ModuleDefinition,service) || definition->version!=RE3_MOD_API_VERSION ||
           !definition->id || !definition->start || !definition->event || !definition->stop){
            FreeLibrary(library);library=nullptr;definition=nullptr;return RE3_MOD_INVALID;
        }
        uint32_t started=RE3_MOD_INVALID;
        try{started=definition->start(root.c_str(),&user);}catch(...){std::terminate();}
        if(started!=RE3_MOD_OK){FreeLibrary(library);library=nullptr;definition=nullptr;user=nullptr;return started;}
        const auto queryService=definition->size>=sizeof(Re3ModuleDefinition)?definition->service:nullptr;
        const Re3ModCallbacks callbacks{sizeof(Re3ModCallbacks),RE3_MOD_API_VERSION,definition->event,user,queryService};
        const auto attached=host->attach(definition->id,&callbacks,&token);
        if(attached!=RE3_MOD_OK){Stop();FreeLibrary(library);library=nullptr;definition=nullptr;user=nullptr;return attached;}
        api=host;return RE3_MOD_OK;
    }
    uint32_t Unload(){
        if(!library)return RE3_MOD_OK;
        const auto result=api->detach(token);
        // HOST_SHUTDOWN already clears registrations before Mod Loader unloads.
        if(result!=RE3_MOD_OK && result!=RE3_MOD_NOT_FOUND)return result;
        Stop();FreeLibrary(library);
        library=nullptr;api=nullptr;definition=nullptr;user=nullptr;token=0;
        return RE3_MOD_OK;
    }
private:
    void Stop() noexcept {try{definition->stop(user);}catch(...){std::terminate();}}
};
}
