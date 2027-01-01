#ifndef RNC_UNIFIED_PLUGIN_API_H
#define RNC_UNIFIED_PLUGIN_API_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Windows x64, default alignment. All callbacks execute on the engine thread.
 * Never pass exceptions or allocation ownership across this C interface. */
#define RNC_PLUGIN_ABI 1u
enum RncGameId {
    RNC_GAME_III = 1, RNC_GAME_VC = 2, RNC_GAME_SA = 3,
    RNC_GAME_LCS = 4, RNC_GAME_VCS = 5
};
#define RNC_GAME_BIT(id) (1u << ((id) - 1u))

struct RncWorldState;

/* Read-only UTF-8 strings and session are borrowed until stop returns. */
typedef struct RncSession {
    uint32_t size;
    uint32_t version;
    uint32_t game_id;
    const char* data_root;
    const char* user_root;
    const char* profile;
    /* Optional V1 extension. Check session->size >= sizeof(RncSession)
     * before accessing these. Unset paths are empty, fps_limit 0 is off. */
    const char* profile_root;
    const char* render_settings;
    uint32_t fps_limit;
    /* Fixed-step plugin clock, independent of the game's simulation.
     * The last two values are updated just before each frame callback. */
    uint32_t logic_hz;
    uint32_t max_steps;
    uint32_t logic_steps;
    double logic_fraction;
    /* Check session size before reading. NULL when unavailable. */
    const struct RncWorldState* world;
} RncSession;

typedef struct RncPlugin {
    uint32_t size;
    uint32_t version;
    uint32_t game_mask;
    /* Return 1 to accept. On failure release all state and return 0.
     * stop runs once per successful start, including zero-frame sessions. */
    int (*start)(const RncSession* session, void** state);
    /* Optional. Zero-based frame index and elapsed wall seconds since the
     * previous frame (zero for the first). This is not a physics timestep. */
    void (*frame)(void* state, uint64_t index, double seconds);
    void (*stop)(void* state);
} RncPlugin;

typedef const RncPlugin* (*RncQueryPluginFn)(uint32_t version);

/* Define RNC_BUILD_PLUGIN before including this header in the .dll or .asi.
 * Export this function directly. Return a descriptor valid until unload or
 * NULL for unsupported versions. Query must have no side effects. */
#if defined(RNC_BUILD_PLUGIN) && defined(_WIN32)
__declspec(dllexport)
#endif
const RncPlugin* RncQueryPlugin(uint32_t version);

#ifdef __cplusplus
}
#endif
#endif
