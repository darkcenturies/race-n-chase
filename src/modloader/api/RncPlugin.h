#pragma once

// A plugin only owns its own storage. Game objects are borrowed for the
// duration of a callback and engine services own all renderer allocations.
#define RNC_EXPORT extern "C" __declspec(dllexport)
#ifdef RNC_PLUGIN_NAME
RNC_EXPORT const char* RncModuleV1() { return RNC_PLUGIN_NAME; }
#else
namespace RncPlugin {
bool available(const char* component);
using Procedure = void (*)();
Procedure procedure(const char* module, const char* name);
template<class T> T resolve(const char* module, const char* name) {
    return reinterpret_cast<T>(procedure(module,name));
}
}
#endif
