#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstring>
#include <filesystem>
#include "RncPlugin.h"
#include "ModData.h"

namespace RncPlugin {
namespace {
struct Entry {
    const char* stem;
    const wchar_t* path;
    HMODULE library = nullptr;
};
Entry entries[] = {
#include "RncPlugins.inc"
    // The optional ABI modules use the same fixed trust boundary.
    {"VehicleDynamics", L"modloader/Vehicle Dynamics/VehicleDynamics.asi"},
#ifndef RNC_UNIFIED
    {"ProjectedShadows", L"modloader/PixelGFX/ProjectedShadows.asi"},
#endif
};

// A session may toggle a provider many times. Keep the code mapped until
// process exit so existing function pointers and in-flight draws stay valid.
// Only the call sites dispatch on the current selection.
HMODULE open(Entry& entry) {
    if (entry.library) return entry.library;
    wchar_t exe[32768];
    const auto count = GetModuleFileNameW(nullptr,exe,32768);
    if (!count || count >= 32768) return nullptr;
    auto path = std::filesystem::path(exe).parent_path() / entry.path;
    HMODULE library = LoadLibraryExW(path.c_str(),nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library) return nullptr;
    const auto id = reinterpret_cast<const char* (*)()>(GetProcAddress(library,"RncModuleV1"));
    if (!id || std::strcmp(id(),entry.stem)) {
        FreeLibrary(library);
        return nullptr;
    }
    return entry.library = library;
}
}
bool available(const char* component) {
    if (!component || !*component) return false;
    for (const auto& row : ModData::NativeModules()) {
        if (row[2] != component) continue;
        for (auto& entry : entries)
            if (row[1] == entry.stem) return open(entry) != nullptr;
        return false;
    }
    return true; // Ordinary asset mods have no native dependency.
}
Procedure procedure(const char* module, const char* name) {
    for (auto& entry : entries)
        if (!std::strcmp(module,entry.stem)) {
            auto library = open(entry);
            return library ? reinterpret_cast<Procedure>(GetProcAddress(library,name)) : nullptr;
        }
    return nullptr;
}
}
