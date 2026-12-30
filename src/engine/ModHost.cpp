#include "ModHost.h"
#include "Registry.h"
#include "SevenRoom.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <exception>
#include <filesystem>
#include <fstream>

namespace {
re3mod::Registry registry;
DWORD owner=0;
bool stopping=false;
// Only the thread that starts the mod host may enter a provider. Registry service
// lookup mutates its recursion stack, including for apparently read-only queries.
thread_local bool hostThread = false;
bool CanQueryServices() noexcept { return hostThread && !stopping; }
uint32_t Attach(const char* id,const Re3ModCallbacks* callbacks,uint64_t* token) noexcept {
    if(!hostThread)return RE3_MOD_WRONG_THREAD;
    try{return registry.Attach(id,callbacks,token);}catch(...){return RE3_MOD_INVALID;}
}
uint32_t Detach(uint64_t token) noexcept {
    if(!hostThread)return RE3_MOD_WRONG_THREAD;
    return registry.Detach(token);
}
const void* Service(const char* id,uint32_t version) noexcept {
    if(!CanQueryServices())return nullptr;
    try{return registry.Service(id,version);}catch(...){std::terminate();}
}
const Re3ModApi api{sizeof(Re3ModApi),RE3_MOD_API_VERSION,Attach,Detach,Service};
std::string requiredError;
}
extern "C" __declspec(dllexport) const Re3ModApi* Re3GetModApi(uint32_t version) noexcept {
    return version==RE3_MOD_API_VERSION && CanQueryServices()?&api:nullptr;
}
bool Re3CampaignProviderAbsent(){
    // A provider can be registered even if it temporarily returns a null service.
    return CanQueryServices() && !registry.Contains("gta2k-campaign");
}
void Re3ModHostStart(){if(owner || stopping)std::terminate();owner=GetCurrentThreadId();hostThread=true;}
void Re3ModHostEvent(uint32_t event){
    if(!hostThread)std::terminate();
    SevenRoom::OnEvent(event);
    try{registry.Dispatch(event);}catch(...){std::terminate();}
    if(event==RE3_MOD_HOST_SHUTDOWN)stopping=true;
}
void Re3ModHostStop(){if(!hostThread || !stopping)std::terminate();hostThread=false;owner=0;}
bool Re3ModHostCheckRequired(const wchar_t* manifest){
    if(!hostThread || !manifest)return false;
    requiredError.clear();
    const std::filesystem::path file(manifest);std::error_code error;
    if(!std::filesystem::exists(file,error) && !error)return true;
    const auto bytes=std::filesystem::file_size(file,error);
    if(error || bytes>65536){requiredError="The required-mod list is invalid.";return false;}
    std::ifstream input(file);
    if(error || !input){requiredError="The required-mod list could not be read.";return false;}
    std::string line;
    while(std::getline(input,line)){
        const auto first=line.find_first_not_of(" \t\r");if(first==std::string::npos || line[first]=='#')continue;
        line=line.substr(first,line.find_last_not_of(" \t\r")-first+1);
        if(line.size()>63 || !registry.Contains(line)){requiredError="A required mod did not load: "+line;return false;}
    }
    if(input.bad()){requiredError="The required-mod list could not be read completely.";return false;}
    return true;
}
bool Re3ModHostValidateRequired(){
    wchar_t executable[32768]{};const auto size=GetModuleFileNameW(nullptr,executable,32768);
    if(!size || size==32768)return false;
    const auto file=std::filesystem::current_path()/"modloader/required.vals";
    if(Re3ModHostCheckRequired(file.c_str()))return true;
    MessageBoxA(nullptr,(requiredError+"\nRestore the complete game package and restart.").c_str(),"Required mod unavailable",MB_OK|MB_ICONERROR);
    return false;
}
