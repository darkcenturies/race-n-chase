// C boundary between the re3 frontend and the pinned Mod Loader's own profile.
#include <stdinc.hpp>
#include "loader.hpp"
#include "CollectionProfile.h"
#include <cstdlib>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <iterator>
#include <fstream>
#include <vector>
#include <string>

namespace {
re3mod::CollectionProfile* CollectionProfile()
{
    static re3mod::CollectionProfile profile;
    static const bool configured = [] {
        const wchar_t* root = _wgetenv(L"GTA_COLLECTION_MOD_MENU");
        return root && *root && profile.Read(root);
    }();
    return configured ? &profile : nullptr;
}

struct RestartResource { std::string name; int startupPriority; };
struct ResourcePolicy {
    std::vector<RestartResource> restart;
    std::vector<std::string> required;
    bool available=false;
    ResourcePolicy(){
        wchar_t path[32768];
        const auto n=GetEnvironmentVariableW(L"GTA_COLLECTION_TABLE_resources",path,32768);
        if(!n || n>=32768)return;
        std::ifstream input(path,std::ios::binary|std::ios::ate);
        if(!input || input.tellg()<=0 || input.tellg()>2097152)return;
        input.seekg(0);
        std::string line;
        while(std::getline(input,line)){
            if(!line.empty() && line.back()=='\r')line.pop_back();
            if(line.find('\0')!=std::string::npos)return;
            const auto tab=line.find('\t');
            if(tab==std::string::npos)continue;
            const auto key=line.substr(0,tab);
            if(key!="restart" && key!="required")continue;
            const auto id=line.substr(tab+1);
            if(id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")!=std::string::npos)return;
            if(key=="restart")restart.push_back({id,-1});
            else required.push_back(id);
        }
        available=input.eof() && !restart.empty() && !required.empty();
    }
};
ResourcePolicy& Policy(){
    static ResourcePolicy policy;
    return policy;
}
RestartResource* Resource(const char* name){
    auto& policy=Policy();
    if(!name || !policy.available)return nullptr;
    for(auto& item:policy.restart)if(!_stricmp(name,item.name.c_str()))return &item;
    return nullptr;
}
}

// The native scanner and direct readers share the same selection for this run.
// Rescans can see the newly saved profile but apply it only on the next launch.
int Re3ModAssetPriority(const char* name,int priority){
    auto* item=Resource(name);
    if(!item)return priority;
    if(item->startupPriority<0)item->startupPriority=priority;
    return item->startupPriority;
}

class Re3ModMenuBridge {
    static Loader::ModInformation* Find(const char* name){
        if(!name || !*name)return nullptr;
        for(auto& ref:loader.mods.GetModsByName())if(!modloader::compare(ref.get().GetName(),name,false))return &ref.get();
        return nullptr;
    }
    // Hot reload requires a complete scan of a plain data folder. A missing
    // directory, partial enumeration or link cannot establish that it is safe.
    static bool RequiresRestart(const std::string& directory,unsigned depth){
        if(depth>32)return true;
        const auto attributes=GetFileAttributesA(directory.c_str());
        if(attributes==INVALID_FILE_ATTRIBUTES || !(attributes&FILE_ATTRIBUTE_DIRECTORY) ||
           (attributes&FILE_ATTRIBUTE_REPARSE_POINT))return true;
        WIN32_FIND_DATAA data{};auto handle=FindFirstFileA((directory+"\\*").c_str(),&data);
        if(handle==INVALID_HANDLE_VALUE)return true;
        struct CloseSearch { HANDLE h; ~CloseSearch(){FindClose(h);} } close{handle};
        do{
            const std::string name=data.cFileName;if(name=="." || name=="..")continue;
            if(data.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)return true;
            if(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY){
                if(RequiresRestart(directory+"\\"+name,depth+1))return true;
            }else if(name.size()>=4 && !_stricmp(name.c_str()+name.size()-4,".val"))return true;
        }while(FindNextFileA(handle,&data));
        return GetLastError()!=ERROR_NO_MORE_FILES;
    }
    static bool RequiresRestart(const Loader::ModInformation& mod){
        return !Policy().available || Resource(mod.GetName().c_str()) || RequiresRestart(loader.gamePath+mod.GetPath(),0);
    }
    static bool Required(const Loader::ModInformation& mod){
        const auto& name=mod.GetName();
        const auto& policy=Policy();
        if(!policy.available)return false;
        return std::any_of(policy.required.begin(),policy.required.end(),[&](const std::string& item){return !_stricmp(name.c_str(),item.c_str());});
    }
public:
    static unsigned Count(){
        if(const auto* profile=CollectionProfile())return unsigned(profile->mods.size());
        return unsigned(loader.mods.GetModsByName().size());
    }
    static bool Read(unsigned index,char* name,unsigned capacity,int* enabled,int* priority,int* restart){
        if(const auto* profile=CollectionProfile()){
            if(index>=profile->mods.size() || !name || !capacity || !enabled || !priority || !restart)return false;
            const auto& mod=profile->mods[index];
            if(mod.name.size()>=capacity)return false;
            std::memcpy(name,mod.name.c_str(),mod.name.size()+1);
            *enabled=mod.enabled;
            *priority=mod.priority;
            *restart=3; // The integrated menu reports pending changes.
            return true;
        }
        auto mods=loader.mods.GetModsByName();if(index>=mods.size() || !name || !capacity || !enabled || !priority || !restart)return false;
        auto& mod=mods[index].get();const auto& value=mod.GetName();if(value.size()>=capacity)return false;
        std::memcpy(name,value.c_str(),value.size()+1);auto& profile=mod.Parent().Profile();
        const bool required=Required(mod);
        *priority=profile.GetPriority(value);
        *enabled=required || (!profile.IsIgnored(value) && *priority>0);
        *restart=required?2:RequiresRestart(mod)?1:0;
        return true;
    }
    static bool Change(const char* name,int enabled,int priority){
        if(!name || enabled<0 || enabled>1 || priority<0 || priority>100)return false;
        if(auto* profile=CollectionProfile()){
            for(auto& mod:profile->mods){
                if(mod.name!=name)continue;
                const bool before=mod.enabled;
                const int oldPriority=mod.priority;
                mod.priority=priority;
                mod.enabled=enabled!=0 && priority!=0;
                if(profile->Write())return true;
                mod.enabled=before;
                mod.priority=oldPriority;
                return false;
            }
            return false;
        }
        auto* mod=Find(name);if(!mod)return false;
        // A missing campaign cannot boot; prevent accidentally disabling it.
        if(!Policy().available || Required(*mod))return false;
        auto& profile=mod->Parent().Profile();if(enabled)profile.UnignoreMod(name);else profile.IgnoreMod(name);
        profile.SetPriority(name,priority);loader.SaveFolderConfig();
        // Code modules cannot be safely hot-swapped by the re3 backend.
        if(!RequiresRestart(*mod)){Loader::Journal changes;changes.emplace(mod->GetName(),Loader::Status::Updated);loader.UpdateFromJournal(changes);}
        return true;
    }
    static bool AssetEnabled(const char* name){
        const auto* item=name?Resource(name):nullptr;
        return item && item->startupPriority>0;
    }
    static void Refresh(){loader.ScanAndUpdate();}
    static int Config(unsigned id){switch(id){case 0:return loader.bEnableMenu;case 1:return loader.bEnablePlugins;case 2:return loader.bEnableLog;case 3:return loader.bImmediateFlush;case 4:return int(loader.maxBytesInLog/(1024*1024));case 5:return loader.bAutoRefresh;default:return -1;}}
    static bool SetConfig(unsigned id,int value){
        // This game's required campaign is itself a loader plugin. Disabling
        // all plugins would prevent it from starting on the next launch.
        if(id==1 && value==0)return false;
        if(id==4){if(value<1 || value>100)return false;loader.maxBytesInLog=uint64_t(value)*1024*1024;}
        else {if(value!=0 && value!=1)return false;switch(id){case 0:loader.bEnableMenu=value!=0;break;case 1:loader.bEnablePlugins=value!=0;break;case 2:loader.bEnableLog=value!=0;break;case 3:loader.bImmediateFlush=value!=0;break;case 5:loader.bAutoRefresh=value!=0;loader.RestartWatcher();break;default:return false;}}
        loader.SaveBasicConfig();return true;
    }
};
extern "C" __declspec(dllexport) unsigned Re3ModMenuCount(){try{return Re3ModMenuBridge::Count();}catch(...){return 0;}}
extern "C" __declspec(dllexport) int Re3ModMenuRead(unsigned i,char* n,unsigned c,int* e,int* p,int* r){try{return Re3ModMenuBridge::Read(i,n,c,e,p,r)?1:0;}catch(...){return 0;}}
extern "C" __declspec(dllexport) int Re3ModMenuChange(const char* n,int e,int p){try{return Re3ModMenuBridge::Change(n,e,p)?1:0;}catch(...){return 0;}}
extern "C" __declspec(dllexport) int Re3ModAssetEnabled(const char* n){try{return Re3ModMenuBridge::AssetEnabled(n)?1:0;}catch(...){return 0;}}
extern "C" __declspec(dllexport) void Re3ModMenuRefresh(){try{Re3ModMenuBridge::Refresh();}catch(...){}}
extern "C" __declspec(dllexport) int Re3ModMenuConfig(unsigned id){try{return Re3ModMenuBridge::Config(id);}catch(...){return -1;}}
extern "C" __declspec(dllexport) int Re3ModMenuSetConfig(unsigned id,int value){try{return Re3ModMenuBridge::SetConfig(id,value)?1:0;}catch(...){return 0;}}
