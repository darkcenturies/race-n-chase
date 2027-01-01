/* Build twice. Each DLL adds its own letter to the same trace. */
#define RNC_BUILD_PLUGIN
#include "RncPluginApi.h"
#include "../RncWorldState.h"
#include <stdio.h>
#include <string.h>
#include <windows.h>

static void record(const RncSession* session, const char* event) {
    wchar_t path[32768];
    FILE* file = NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, session->user_root, -1,
                            path, _countof(path)) &&
        !wcscat_s(path, _countof(path), L"\\events.txt") &&
        !_wfopen_s(&file, path, L"ab")) {
        fprintf(file, "%s%d\n", event, ORDERED_ID);
        fclose(file);
    }
}

static int start(const RncSession* session, void** state) {
    if (session->size < sizeof(RncSession) || session->version != RNC_PLUGIN_ABI ||
        !session->profile_root[0] || !strstr(session->render_settings, "render.ini") ||
        session->fps_limit != 144 || session->logic_hz != 1000 || session->max_steps != 2 ||
        session->logic_fraction != 0 || session->logic_steps != 0)
        return 0;
    *state = (void*)session;
    record(session, "start");
    return 1;
}

static void frame(void* state, uint64_t index, double seconds) {
    const RncSession* session = (const RncSession*)state;
    if (session->logic_fraction < 0 || session->logic_fraction >= 1 ||
        (index == 0 && (seconds != 0 || session->logic_steps)) ||
        (index == 1 && session->logic_steps != 2))
        record(session, "invalid");
    record(session, "frame");
    if (session->world && session->world->size >= sizeof(RncWorldState) &&
        session->world->ticks == 1 && (session->world->flags & RNC_WORLD_PLAYER))
        record(session, "player");
}

static void stop(void* state) {
    record((const RncSession*)state, "stop");
}

const RncPlugin* RncQueryPlugin(uint32_t version) {
    static const RncPlugin plugin = {
        sizeof(RncPlugin), RNC_PLUGIN_ABI, RNC_GAME_BIT(1), start, frame, stop
    };
    return version == RNC_PLUGIN_ABI ? &plugin : NULL;
}
