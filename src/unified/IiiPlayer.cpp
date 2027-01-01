#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdlib>
#include "RncPlayer.h"

namespace {
const RncPlayerContext* active;
int run(const RncPlayerContext* ctx) {
    if (!ctx || ctx->abi != RNC_PLAYER_ABI || ctx->size < sizeof(*ctx) || active) return 1;
    if (_putenv_s("GTA_COLLECTION_ORIGINAL", ctx->dataUtf8) ||
        _putenv_s("GTA_COLLECTION_USERFILES", ctx->userUtf8) ||
        _putenv_s("GTA_COLLECTION_CACHE", "")) return 1;
    char view[2]{};
    if (GetEnvironmentVariableA("RNC_CLASSIC_VIEW", view, sizeof(view)) != 1 ||
        (view[0] != '0' && view[0] != '1') || _putenv_s("RNC_CLASSIC_VIEW", view)) return 1;
    active = ctx;
    char args[] = "";
    int status = WinMain(GetModuleHandle(nullptr), nullptr, args, SW_SHOWNORMAL);
    active = nullptr;
    return status;
}
}
void RncIIIFrame() {
    if (active && active->onFrame) active->onFrame(active->opaque);
}
extern "C" __declspec(dllexport) const RncPlayer* RncQueryPlayer() {
    static const RncPlayer player{RNC_PLAYER_ABI, sizeof(RncPlayer), 1, run};
    return &player;
}

#include "WorldAdapter.inc"
