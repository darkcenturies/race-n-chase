/* This DLL exercises the C interface without linking any game or renderer. */
#define RNC_BUILD_PLUGIN
#include "RncPluginApi.h"
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

typedef struct Trace {
    const RncSession* session;
    FILE* file;
    uint64_t count;
} Trace;

static int start(const RncSession* session, void** state) {
    if (!session || session->size < sizeof(RncSession) || session->version != RNC_PLUGIN_ABI)
        return 0;
    wchar_t path[32768];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, session->user_root, -1,
                             path, _countof(path)) ||
        wcscat_s(path, _countof(path), L"\\rnc-example.log"))
        return 0;

    Trace* trace = (Trace*)calloc(1, sizeof(Trace));
    if (!trace) return 0;
    /* Never overwrite a previous test trace. */
    if (_wfopen_s(&trace->file, path, L"wbx")) {
        free(trace);
        return 0;
    }
    trace->session = session;
    fprintf(trace->file, "start %u %s\n", session->game_id, session->profile);
    fflush(trace->file);
    *state = trace;
    return 1;
}

static void frame(void* state, uint64_t index, double seconds) {
    Trace* trace = (Trace*)state;
    if (trace->count != index || seconds < 0 || (!index && seconds != 0))
        fputs("invalid frame\n", trace->file);
    if (!index) {
        fputs("frame 0\n", trace->file);
        fflush(trace->file);
    }
    ++trace->count;
}

static void stop(void* state) {
    Trace* trace = (Trace*)state;
    fprintf(trace->file, "stop %llu %s\n", (unsigned long long)trace->count,
            trace->session->data_root);
    fclose(trace->file);
    free(trace);
}

const RncPlugin* RncQueryPlugin(uint32_t version) {
    static const RncPlugin plugin = {
        sizeof(RncPlugin), RNC_PLUGIN_ABI,
        RNC_GAME_BIT(RNC_GAME_III) | RNC_GAME_BIT(RNC_GAME_VC) | RNC_GAME_BIT(RNC_GAME_SA) |
        RNC_GAME_BIT(RNC_GAME_LCS) | RNC_GAME_BIT(RNC_GAME_VCS),
        start, frame, stop
    };
    return version == RNC_PLUGIN_ABI ? &plugin : NULL;
}
