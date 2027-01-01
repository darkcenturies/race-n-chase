#include "CampaignRecovery.h"

static_assert(COMMAND_DECLARE_MISSION_FLAG == 0x185 &&
              COMMAND_DECLARE_FORT_STAUNTON_DESTROYED_FLAG == 0x619 &&
              COMMAND_CREATE_OBJECT_NO_OFFSET == 0x2a0 && COMMAND_DONT_REMOVE_OBJECT == 0x1cc &&
              COMMAND_SLIDE_OBJECT == 0x353 && COMMAND_IS_PLAYER_PLAYING == 0x25b &&
              COMMAND_GOTO_IF_FALSE == 0x4d && COMMAND_GET_PLAYER_CHAR == 0x1fa &&
              ARGUMENT_GLOBAL == 204 && ARGUMENT_INT32 == 6 && ARGUMENT_FLOAT == 9,
              "Review Stories script declaration encoding");

static rnc_campaign::StoriesRecovery recovery;
static bool overlaysChecked;

void RncResetCampaignRecovery()
{
    recovery.begin({CTheScripts::ScriptSpace, CTheScripts::MainScriptSize});
    overlaysChecked = false;
}

void RecoverLCSWorldBuildingSwapState()
{
    CTheScripts::FSDestroyedFlag = recovery.worldOffset(CTheScripts::OnAMissionFlag);
    RncStoryEvent("world_flag_bound", CTheScripts::FSDestroyedFlag != 0);
}

void CTheScripts::RebindPlayerPedScriptHandle()
{
    CPlayerPed* player = CWorld::Players[CWorld::PlayerInFocus].m_pPed;
    if (!player || !recovery.character ||
        *GetPointerToScriptVariable(4*recovery.player) != CWorld::PlayerInFocus) return;
    *GetPointerToScriptVariable(4*recovery.character) = CPools::GetPedPool()->GetIndex(player);
    RncStoryEvent("player_handle_restored", CWorld::PlayerInFocus);
}

void CTheScripts::RebindWorldDoorScriptHandles(bool reloadContract)
{
    if (!ScriptSpace) return;
    if (reloadContract || !overlaysChecked) {
        // Inspect one overlay at a time in separate storage. Reads here do not
        // start missions, execute bytecode or replace the live script space.
        RncStoryEvent("recovery_scan_begin", NumberOfMissionScripts);
        uint8* bytes = static_cast<uint8*>(malloc(LargestMissionScriptSize));
        if (!bytes) RncStoryFailure(-1);
        for (int i=0; i<NumberOfMissionScripts; ++i) {
            const unsigned size = RncStorySize(i);
            if (!size || size > LargestMissionScriptSize ||
                RncStoryRead(i, bytes, LargestMissionScriptSize) != int(size))
                RncStoryFailure(i);
            recovery.overlay({bytes, size}, NumberOfUsedObjects);
        }
        free(bytes);
        overlaysChecked = true;
        RncStoryEvent("recovery_scan_end", NumberOfMissionScripts);
    }
    CObjectPool* pool = CPools::GetObjectPool();
    unsigned bound = 0;
    for (unsigned key=2; key<recovery.limit; ++key) {
        const auto& row = recovery.objects[key];
        if (!row.ready() || row.model >= NumberOfUsedObjects) continue;
        const int model = UsedObjectArray[row.model].index;
        if (model < 0) continue;
        auto matches = [&](CObject* object) {
            if (!object || object->ObjectCreatedBy != MISSION_OBJECT ||
                object->GetModelIndex() != model) return false;
            const CVector& p = object->GetPosition();
            return row.contains(p.x, p.y, p.z);
        };
        int32* handle = GetPointerToScriptVariable(4*key);
        // GetAt assumes the upper handle bits are a valid pool index.
        if (*handle >= 0 && (*handle >> 8) < pool->GetSize() && matches(pool->GetAt(*handle))) {
            ++bound;
            continue;
        }
        CObject* found = nil;
        for (int i=0; i<pool->GetSize(); ++i) {
            CObject* candidate = pool->GetSlot(i);
            if (!matches(candidate)) continue;
            if (found) { found = nil; break; }
            found = candidate;
        }
        if (found) {
            *handle = pool->GetIndex(found);
            ++bound;
        }
    }
    if (reloadContract) RncStoryEvent("moving_handles_bound", int(bound));
}
