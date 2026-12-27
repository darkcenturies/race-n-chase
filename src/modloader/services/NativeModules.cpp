#include "ModuleLibrary.h"
#pragma warning(push)
#pragma warning(disable:4201)
#include "modloader/modloader.h"
#pragma warning(pop)
#include <cstring>
#include <list>
#include <algorithm>
#include <memory>

namespace {
const Re3ModApi* api=nullptr;
std::list<std::pair<const modloader_file_t*,std::unique_ptr<re3mod::ModuleLibrary>>> modules;
int Startup(modloader_plugin_t* plugin){
    if(!plugin->loader || plugin->loader->game_id!=MODLOADER_GAME_RE3)return 1;
    const auto get=reinterpret_cast<Re3GetModApiFn>(GetProcAddress(GetModuleHandleW(nullptr),"Re3GetModApi"));
    api=get?get(RE3_MOD_API_VERSION):nullptr;
    return api?0:1;
}
int Behaviour(modloader_plugin_t*,modloader_file_t* file){
    if((file->flags&MODLOADER_FF_IS_DIRECTORY) || _stricmp(file->buffer+file->pos_filext,"val"))return MODLOADER_BEHAVIOUR_NO;
    file->behaviour=0x5245334d00000000ULL|file->hash;
    return MODLOADER_BEHAVIOUR_YES;
}
int InstallImpl(modloader_plugin_t* plugin,const modloader_file_t* file){
    if(plugin->loader->has_game_started || plugin->loader->has_game_loaded){
        plugin->loader->Log("Native module changes require restarting the game.");return 1;
    }
    if(!api || std::any_of(modules.begin(),modules.end(),[&](const auto& entry){return entry.first==file;}))return 1;
    auto module=std::make_unique<re3mod::ModuleLibrary>();
    std::string relative(file->buffer);std::replace(relative.begin(),relative.end(),'\\','/');
    const auto path=std::filesystem::path(relative);
    if(path.is_absolute() || path.has_root_name())return 1;
    for(const auto& part:path)if(part=="..")return 1;
    const auto root=std::filesystem::path(plugin->loader->gamepath);
    // pos_filedir marks the path within the selected mod folder.
    const auto directory=root/std::filesystem::path(std::string(file->buffer,file->pos_filedir));
    const auto status=module->Load(api,root/path,directory);
    if(status!=RE3_MOD_OK){plugin->loader->Log("Native module rejected: %s (status %u)",file->buffer,status);return 1;}
    modules.emplace_back(file,std::move(module));return 0;
}
int Install(modloader_plugin_t* plugin,const modloader_file_t* file){
    try{return InstallImpl(plugin,file);}catch(...){plugin->loader->Log("Native module installation failed: %s",file->buffer);return 1;}
}
int Uninstall(modloader_plugin_t* plugin,const modloader_file_t* file){
    if(plugin->loader->has_game_started || plugin->loader->has_game_loaded){
        plugin->loader->Log("Native module changes require restarting the game.");return 1;
    }
    const auto found=std::find_if(modules.begin(),modules.end(),[&](const auto& entry){return entry.first==file;});if(found==modules.end())return 0;
    if(found->second->Unload()!=RE3_MOD_OK)return 1;
    modules.erase(found);return 0;
}
int Reinstall(modloader_plugin_t* plugin,const modloader_file_t*){
    plugin->loader->Log("Native module changes require restarting the game.");return 1;
}
int Shutdown(modloader_plugin_t*){
    for(auto module=modules.rbegin();module!=modules.rend();++module)if(module->second->Unload()!=RE3_MOD_OK)return 1;
    modules.clear();api=nullptr;return 0;
}
}
BOOL WINAPI DllMain(HINSTANCE,DWORD reason,LPVOID reserved){
    if(reason==DLL_PROCESS_DETACH && reserved)
        for(auto& entry:modules)entry.second->AbandonAtProcessExit();
    return TRUE;
}
extern "C" __declspec(dllexport) void GetLoaderVersion(uint8_t* major,uint8_t* minor,uint8_t* revision){
    *major=MODLOADER_VERSION_MAJOR;*minor=MODLOADER_VERSION_MINOR;*revision=MODLOADER_VERSION_REVISION;
}
extern "C" __declspec(dllexport) void GetPluginData(modloader_plugin_t* plugin){
    static const char* extensions[]={"val"};
    plugin->extable=extensions;plugin->extable_len=1;
    plugin->OnStartup=Startup;plugin->OnShutdown=Shutdown;plugin->GetBehaviour=Behaviour;
    plugin->InstallFile=Install;plugin->UninstallFile=Uninstall;plugin->ReinstallFile=Reinstall;
}
