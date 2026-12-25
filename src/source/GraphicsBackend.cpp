#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "GraphicsBackend.h"
#include <fstream>
#include <stdexcept>
#include <string>
#ifdef GTA2K_NATIVE_D3D9_BACKEND
#include <delayimp.h>
#include <cstring>
namespace {
HMODULE graphicsLibrary=nullptr;
FARPROC WINAPI GraphicsDelayHook(unsigned notification,PDelayLoadInfo info){
    if(notification==dliNotePreLoadLibrary && _stricmp(info->szDll,"d3d9.dll")==0)
        return reinterpret_cast<FARPROC>(graphicsLibrary);
    return nullptr;
}
}
ExternC const PfnDliHook __pfnDliNotifyHook2=GraphicsDelayHook;

void Gta2kPrepareGraphicsBackend(const std::filesystem::path& root){
    wchar_t executable[32768]{};
    const auto size=GetModuleFileNameW(nullptr,executable,32768);
    if(!size || size>=32768)throw std::runtime_error("Cannot identify the graphics executable");
    const bool vulkan=_wcsicmp(std::filesystem::path(executable).filename().c_str(),L"re3-vulkan.exe")==0;
    std::filesystem::path library;
    wchar_t configured[32768]{};
    const DWORD count=GetEnvironmentVariableW(L"GTA_COLLECTION_USERFILES",configured,32768);
    const auto files=count && count<32768 ? std::filesystem::path(configured) : root/L"userfiles";
    std::filesystem::create_directories(files);
    if(vulkan){
        library=root/L"renderers/vulkan/d3d9.dll";
        SetEnvironmentVariableW(L"DXVK_LOG_PATH",files.c_str());
        const auto cache=files/L"dxvk-cache";std::filesystem::create_directories(cache);
        SetEnvironmentVariableW(L"DXVK_SHADER_CACHE_PATH",cache.c_str());
    }else{
        wchar_t system[32768]{};const auto length=GetSystemDirectoryW(system,32768);
        if(!length || length>=32768)throw std::runtime_error("Cannot locate native Direct3D 9");
        library=std::filesystem::path(system)/L"d3d9.dll";
    }
    graphicsLibrary=LoadLibraryExW(library.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if(!graphicsLibrary || !GetProcAddress(graphicsLibrary,"Direct3DCreate9"))
        throw std::runtime_error(vulkan?"Cannot load the bundled Vulkan renderer. Check the Vulkan driver and restore the complete mod files.":"Cannot load native Direct3D 9.");
    // Keep the module loaded through engine/trainer destruction and process exit.
    std::ofstream log(files/L"graphics-backend.log");
    log<<"backend="<<(vulkan?"Vulkan (DXVK)":"Native Direct3D 9")<<"\nlibrary="<<library.u8string()<<'\n';
}
#endif
