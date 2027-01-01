extern bool CollectionProfileRunning();
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <filesystem>
#include <stdexcept>
#include "RuntimeStartup.h"
#ifdef GTA2K_NATIVE_D3D9_BACKEND
#include "GraphicsBackend.h"
#endif
bool Re3RuntimeStartup(){
    try{
        wchar_t executable[32768]{};const auto size=GetModuleFileNameW(nullptr,executable,32768);
        if(!size || size==32768)throw std::runtime_error("Cannot locate the executable directory.");
#ifdef RNC_UNIFIED
        const auto root = std::filesystem::current_path();
#else
        const auto root = CollectionProfileRunning() ? std::filesystem::current_path() : std::filesystem::path(executable).parent_path();
#endif
        if(!SetCurrentDirectoryW(root.c_str()))throw std::runtime_error("Cannot select the executable directory.");
#ifdef GTA2K_NATIVE_D3D9_BACKEND
        Gta2kPrepareGraphicsBackend(root);
#endif
        return true;
    }catch(const std::exception& error){MessageBoxA(nullptr,error.what(),"Renderer startup",MB_OK|MB_ICONERROR);return false;}
}
