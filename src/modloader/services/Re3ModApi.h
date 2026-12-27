#ifndef RE3_MOD_API_H
#define RE3_MOD_API_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* In-process Windows x64 ABI. Calls and callbacks belong to the engine thread.
 * No C++ objects, allocation ownership or exceptions cross this boundary.
 * A module must detach before its DLL is unloaded. Live reload is unsupported.
 */
#define RE3_MOD_API_VERSION 1u
enum Re3ModStatus {
    RE3_MOD_OK = 0, RE3_MOD_INVALID = 1, RE3_MOD_DUPLICATE = 2,
    RE3_MOD_BUSY = 3, RE3_MOD_NOT_FOUND = 4, RE3_MOD_WRONG_THREAD = 5
};
enum Re3ModEvent {
    RE3_MOD_PROCESS = 1, RE3_MOD_RENDER_WORLD = 2,
    RE3_MOD_GAME_SHUTDOWN = 3, RE3_MOD_HOST_SHUTDOWN = 4,
    RE3_MOD_RENDERER_SHUTDOWN = 5
};
typedef void (*Re3ModCallback)(void* user, uint32_t event);
typedef const void* (*Re3ModServiceQuery)(void* user, uint32_t version);
typedef struct Re3ModCallbacks {
    uint32_t size;
    uint32_t version;
    Re3ModCallback event;
    void* user;
    Re3ModServiceQuery service;
} Re3ModCallbacks;
typedef struct Re3ModApi {
    uint32_t size;
    uint32_t version;
    uint32_t (*attach)(const char* id, const Re3ModCallbacks*, uint64_t* token);
    uint32_t (*detach)(uint64_t token);
    /* Borrowed until detach. Call on the engine thread; never cache across
     * lifecycle callbacks or module unload. Missing/disabled modules return NULL.
     * Read-only lookup is allowed during callbacks, including native operations
     * invoked by a module. Registration, detachment and recursive lifecycle
     * dispatch stay blocked during events or queries. Provider-query cycles
     * return NULL; at most 32 nested distinct providers can be queried.
     */
    const void* (*service)(const char* module_id, uint32_t version);
} Re3ModApi;
/* Resolve Re3GetModApi from the executable, then request this exact ABI version.
 * The pointer is borrowed until host shutdown. Unsupported versions return NULL.
 */
typedef const Re3ModApi* (*Re3GetModApiFn)(uint32_t version);
/* Native DLL payloads use the .val extension. Mod Loader owns selection;
 * its backend owns registration and library lifetime. The directory string is
 * an absolute UTF-8 path without a trailing separator, borrowed during start
 * only. stop is called exactly once after a
 * successful start, after callbacks have been detached. Functions must not throw.
 */
typedef struct Re3ModuleDefinition {
    uint32_t size;
    uint32_t version;
    const char* id;
    uint32_t (*start)(const char* directory, void** user);
    Re3ModCallback event;
    void (*stop)(void* user);
    Re3ModServiceQuery service;
} Re3ModuleDefinition;
typedef const Re3ModuleDefinition* (*Re3QueryModuleFn)(uint32_t version);
#ifdef __cplusplus
}
#endif
#endif
