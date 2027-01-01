#include "CampaignCore.h"
#include <stddef.h>
#include <stdlib.h>

extern "C" int RncStoryRead(int, void*, unsigned);
extern "C" unsigned RncStorySize(int);
extern "C" void RncStoryEvent(const char*, int);

// Validate before the native loader writes globals or allocates threads.
// The directory embedded in the save describes the program it suspended.
bool RncRestoreCampaign(uint8* buf, uint32 size)
{
    const unsigned bytes = RncStorySize(-1);
    if (!bytes) return false;
#ifdef COMPATIBLE_SAVES
    const unsigned ip = 2*sizeof(uint32) + 8;
#else
    const unsigned ip = offsetof(CRunningScript, m_nIp);
#endif
#ifdef RNC_DYNAMIC_SCRIPT_SPACE
    // Two additional words follow the script-data size in this save layout.
    const unsigned extra = 2*sizeof(uint32);
    const uint8* mainBytes = CTheScripts::ScriptSpace;
#else
    const unsigned extra = 0;
    // The classic loader calls Init inside LoadAllScripts. Its old live buffer
    // may still belong to the previous session, so use the mounted bytes here.
    uint8* mainBytes = static_cast<uint8*>(malloc(bytes));
    if (!mainBytes) return false;
    if (RncStoryRead(-1, mainBytes, bytes) != int(bytes)) {
        free(mainBytes);
        return false;
    }
#endif
    const rnc_campaign::SaveLayout layout = {
        SCRIPT_DATA_SIZE, extra, CRunningScript::nSaveStructSize, MAX_NUM_SCRIPTS, ip, MAX_STACK_DEPTH
    };
    const bool valid = layout.valid({buf, size}, {mainBytes, bytes}, RncStorySize(-2));
#ifndef RNC_DYNAMIC_SCRIPT_SPACE
    free(mainBytes);
#endif
    if (!valid) {
        RncStoryEvent("save_script_mismatch", int(size));
        return false;
    }
#ifdef RNC_DYNAMIC_SCRIPT_SPACE
    if (!CTheScripts::LoadAllScripts(buf, size)) return false;
#else
    CTheScripts::LoadAllScripts(buf, size);
#endif
    RncStoryEvent("save_scripts_restored", int(size));
    return true;
}
