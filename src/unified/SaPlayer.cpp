#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "RncPlayer.h"
#include <string>
#include <stdlib.h>

int RncSaMain(int argc, char** argv);
namespace {
const RncPlayerContext* active;
int run(const RncPlayerContext* ctx) {
    if (!ctx || ctx->abi != RNC_PLAYER_ABI || ctx->size < sizeof(*ctx) || active) return 1;
    // The MinGW UCRT may have initialized its environment before the MSVC host.
    char renderer[33]{};
    if (GetEnvironmentVariableA("GTASA_RENDERER", renderer, sizeof(renderer)) >= sizeof(renderer) ||
        _putenv_s("GTASA_USER_DIR", ctx->userUtf8) || _putenv_s("GTASA_RENDERER", renderer)) return 1;
    active = ctx;
    char name[] = "gta_sa", flag[] = "--data";
    std::string root(ctx->dataUtf8);
    char* args[] = {name, flag, &root[0], nullptr};
    int status = RncSaMain(3, args);
    active = nullptr;
    return status;
}
}
extern "C" void RncSaFrame() {
    if (active && active->onFrame) active->onFrame(active->opaque);
}
extern "C" __declspec(dllexport) const RncPlayer* RncQueryPlayer() {
    static const RncPlayer player = {RNC_PLAYER_ABI, sizeof(RncPlayer), 3, run};
    return &player;
}

#include "WorldAdapter.inc"
