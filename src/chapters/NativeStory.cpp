#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <cstdio>
#include <fstream>
#include <vector>
#include <utility>
#include <string>
#include <filesystem>
#include <cstring>
#include <cstdlib>
#include "../unified/WorldFeed.h"
#include "core/ModCore.h"
namespace fs=std::filesystem;
static fs::path game,extras,user;
static std::string saves;
static std::vector<std::pair<fs::path,fs::path>> aliases;

// Only substitute an exact known input. The chapter owns the rules, and
// overrides in the writable mount still take precedence over every alias.
static bool matchingFile(const fs::path& path,const std::string& expected) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if (!in || expected.size()!=64) return false;
    const auto size=in.tellg();
    if (size<=0 || size>16*1024*1024) return false;
    std::vector<unsigned char> data(static_cast<size_t>(size));
    if (!in.seekg(0).read(reinterpret_cast<char*>(data.data()),size)) return false;
    unsigned char hash[32];
    BCRYPT_ALG_HANDLE alg=nullptr;
    if (BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) return false;
    BCRYPT_HASH_HANDLE handle=nullptr;
    auto status=BCryptCreateHash(alg,&handle,nullptr,0,nullptr,0,0);
    if (status>=0) {
        status=BCryptHashData(handle,data.data(),static_cast<ULONG>(data.size()),0);
        if (status>=0) status=BCryptFinishHash(handle,hash,sizeof hash,0);
        BCryptDestroyHash(handle);
    }
    BCryptCloseAlgorithmProvider(alg,0);
    if (status<0) return false;
    std::string hex;
    for (auto byte:hash) {
        hex+="0123456789abcdef"[byte>>4];
        hex+="0123456789abcdef"[byte&15];
    }
    return expected==hex;
}
static bool relativePath(const fs::path& p) {
    if (p.empty() || p.has_root_path()) return false;
    for (const auto& part:p)
        if (part==".." || part.native().find(L':')!=std::wstring::npos) return false;
    return true;
}
static void readAliases() {
    std::ifstream rules(extras/"fallbacks.tsv");
    std::string line;
    while (std::getline(rules,line)) {
        auto a=line.find('\t'),b=line.rfind('\t');
        if (a==b || line.front()=='#') continue;
        auto from=fs::u8path(line.substr(0,a)),to=fs::u8path(line.substr(b+1));
        if (!relativePath(from) || !relativePath(to)) continue;
        if (fs::is_regular_file(extras/to) && matchingFile(game/from,line.substr(a+1,b-a-1)))
            aliases.emplace_back(from.make_preferred(),extras/to);
    }
}
static fs::path readPath(const char* name) {
    fs::path file(name);
    if (file.is_absolute()) return file;
    std::error_code ec;
    auto resolved = fs::absolute(file,ec).lexically_normal();
    if (ec || fs::is_regular_file(resolved,ec)) return file;
    auto relative=resolved.lexically_relative(user);
    if (relative.empty() || *relative.begin()=="..") return file;
    if (fs::is_regular_file(extras/relative,ec)) return extras/relative;
    for (const auto& alias:aliases)
        if (!_wcsicmp(alias.first.c_str(),relative.c_str())) return alias.second;
    return game/relative;
}
extern "C" const wchar_t* RncVcReadPath(const char* name) {
    thread_local fs::path path;
    path=readPath(name);
    return path.c_str();
}
extern "C" const char* RncVcUtf8Path(const char* name) {
    thread_local std::string path;
    path=readPath(name).u8string();
    return path.c_str();
}
extern "C" FILE* RncVcOpen(const char* name,const char* mode) {
    if (!name || !mode) return nullptr;
    if (*mode!='r' || std::strchr(mode,'+')) return std::fopen(name,mode);
    return _wfopen(RncVcReadPath(name),fs::path(mode).c_str());
}
extern "C" const char* RncVcUser(){return saves.c_str();}
extern "C" void RncVcFrame(){}
extern "C" void RncSaFrame(){}
static RncWorldState world{sizeof(RncWorldState)};
bool RncWorldListening(){return true;}
void RncWorldStep(unsigned ms,bool present,bool mission,int model,
                  float x,float y,float z,float vx,float vy,float vz){
    RncUpdateWorld(world,ms,present,mission,model,x,y,z,vx,vy,vz);
    RncModWorld(&world);
    static const bool trace=std::getenv("RNC_CHAPTER_TRACE")!=nullptr;
    if (trace && present && (world.ticks%30)==0)
        std::fprintf(stderr,"chapter tick %llu mission=%d model=%d xyz=%.2f %.2f %.2f\n",
            static_cast<unsigned long long>(world.ticks),int(mission),model,x,y,z);
}
extern "C" {
int __mingw_module_is_dll=0;
[[noreturn]] void _amsg_exit(int) { std::abort(); }
}
using Init = void(*)();
#define INIT_TABLE(id,sectionName,low) \
    static Init id##First __attribute__((section(sectionName low),used))=nullptr; \
    static Init id##Last __attribute__((section(sectionName "$Z"),used))=nullptr
INIT_TABLE(guard,".ctors.65535","");
INIT_TABLE(early,".ctors.65435","");
INIT_TABLE(runtime,".ctors","");
INIT_TABLE(vice,".vc","$A");
INIT_TABLE(stories,".lc","$A");
INIT_TABLE(extended,".sa","$A");
static void initialize(Init* first, Init* last) {
    for (auto p=last; p>first+1;) {
        auto fn=*--p;
        if(fn) fn();
    }
}
extern int viceMain(int,char**) asm("vc__Z9RncVcMainiPPc");
extern int storiesMain(int,char**) asm("lc__Z9RncVcMainiPPc");
extern int extendedMain(int,char**) asm("sa__Z9RncSaMainiPPc");
extern "C" int RncStoryBegin(const wchar_t* layout,const wchar_t* root,
                             const wchar_t* resources,const wchar_t* files) {
    static bool started=false;
    if(started) return 1;
    started=true;
    initialize(&guardFirst,&guardLast);
    initialize(&earlyFirst,&earlyLast);
    initialize(&runtimeFirst,&runtimeLast);
    try {
        user=files;
        game=root;
        extras=resources;
        saves=user.string();
        if (saves.size()>210 || fs::path(saves)!=user || !fs::is_directory(game)) return 1;
        char app[]="reGTA";
        if (!std::wcscmp(layout,L"sa-pc")) {
            if (_putenv_s("GTASA_USER_DIR",user.u8string().c_str()) ||
                _putenv_s("GTASA_RENDERER","vulkan")) return 1;
            char flag[]="--data";
            auto base=game.u8string();
            char* args[]={app,flag,base.data(),nullptr};
            initialize(&extendedFirst,&extendedLast);
            return extendedMain(3,args);
        }
        if(!fs::is_directory(extras)) return 1;
        readAliases();
        for(auto dir:{"audio","data","models","text","textures","txd"})
            fs::create_directory(user/dir);
        fs::current_path(user);
        char* args[]={app,nullptr};
        if (!std::wcscmp(layout,L"vc-pc")) {
            initialize(&viceFirst,&viceLast);
            return viceMain(1,args);
        }
        if (!std::wcscmp(layout,L"lcs-pc")) {
            initialize(&storiesFirst,&storiesLast);
            return storiesMain(1,args);
        }
    } catch (const std::exception& e) {std::fprintf(stderr,"%s\n",e.what());}
    return 1;
}
