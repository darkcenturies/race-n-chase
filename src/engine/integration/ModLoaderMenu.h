#pragma once
#include <stdint.h>

// Versioned Windows x64 interface. The DLL owns its static strings until
// process exit. All frame data and output buffers belong to the caller.
namespace ModMenu {
enum Page : int32_t { Configuration, Modifications, Detail };
enum Action : int32_t { Config, Refresh, List, Back, Entry, Previous, Next, Toggle, Hint, Priority };
struct Item { const char* id; const char* name; int32_t enabled, waiting; };
using Register = void (*)(Page, Action, int32_t, const char*);
struct Api {
    uint32_t size;
    const char* (*key)(int slot);
    void (*populate)(Register add, int count, int visible, int pages);
    void (*order)(const Item* items, int count, int* indices, int* on, int* waiting);
    int (*find)(const Item* items, int count, const int* indices, const char* search);
    const char* (*alternative)(const char* id);
    const char* (*label)(const char* key);
};
constexpr uint32_t version = 1;
using GetApi = const Api* (*)(uint32_t);
}

extern "C" const ModMenu::Api* GetModLoaderMenu(uint32_t requested);
