#define RNC_BUILD_PLUGIN
#include "RncPluginApi.h"
#include <stdlib.h>
#include <windows.h>

/* Matching symbol names alone are insufficient to select this ABI. */
__declspec(dllexport) const char* RncModuleV1(void) { return "WrongProvider"; }
__declspec(dllexport) int FrameLimit(unsigned index) { return 120; }

/* The host must reject the descriptor before invoking either callback. */
static int start(const RncSession* session, void** state) {
    (void)session;
    (void)state;
    abort();
}
static void stop(void* state) {
    (void)state;
    abort();
}

const RncPlugin* RncQueryPlugin(uint32_t version) {
    static const RncPlugin invalid[] = {
        {4, RNC_PLUGIN_ABI, RNC_GAME_BIT(RNC_GAME_III), start, NULL, stop},
        {sizeof(RncPlugin), RNC_PLUGIN_ABI + 1, RNC_GAME_BIT(RNC_GAME_III), start, NULL, stop},
        {sizeof(RncPlugin), RNC_PLUGIN_ABI, RNC_GAME_BIT(RNC_GAME_III), start, NULL, NULL},
        {sizeof(RncPlugin), RNC_PLUGIN_ABI, RNC_GAME_BIT(RNC_GAME_VC), start, NULL, stop}
    };
    char number[2];
    if (version != RNC_PLUGIN_ABI || GetEnvironmentVariableA("RNC_TEST_INVALID", number, 2) != 1 ||
        *number < '0' || *number > '3') return NULL;
    return &invalid[*number - '0'];
}
