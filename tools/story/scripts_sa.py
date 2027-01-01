"""Connect the disposable reSA source tree to the Chapters mission reader.

The base campaign uses RncStoryRead. User-selected MPACK/SCR.SCM packs and
the separate streamed script.img retain their own upstream loading paths.
"""
from pathlib import Path


_EVENT = 'extern "C" void RncStoryEvent(const char* type, int value);'
_READER = 'extern "C" int RncStoryRead(int index, void* dest, unsigned capacity);'
_PLATFORM = '#include "../skeleton/platform.h"'


def _include(header: str, *declarations: str) -> tuple[str, str]:
    anchor = f'#include "{header}"'
    return anchor, "\n".join((anchor, *declarations))


def _after(anchor: str, addition: str) -> tuple[str, str]:
    return anchor, anchor + "\n" + addition


def patch(root: Path) -> None:
    """Apply once, validating all anchors before writing any file."""
    game = root / "src/Game"
    changes = {
        "Control/script.cpp": [
            _include("script.h", _PLATFORM, _READER, _EVENT),
            ("    if (!CGame::bMissionPackGame)\n    {\n"
             '        CFileMgr::SetDir("data\\\\script");\n'
             '        s_native id = CFileMgr::OpenFile("main.scm", "rb");\n'
             "        CFileMgr::Read(id, (char *)ScriptSpace, SIZE_MAIN_SCRIPT);\n"
             "        CFileMgr::CloseFile(id);\n    }",
             """    int rncMainBytes = 0;
    if (!CGame::bMissionPackGame)
    {
        rncMainBytes = RncStoryRead(-1, ScriptSpace, SIZE_MAIN_SCRIPT);
        if (rncMainBytes <= 0 || rncMainBytes > SIZE_MAIN_SCRIPT)
            psFatalErrorMessage("Cannot read the chapter's main script.");
    }"""),
            _after("    ReadMultiScriptFileOffsetsFromScript();",
                   """    if (!CGame::bMissionPackGame &&
        (MainScriptSize != (UInt32)rncMainBytes || LargestMissionScriptSize > SIZE_MISSION_SCRIPT))
        psFatalErrorMessage("The chapter's mission directory does not fit the script buffers.");"""),
            _after("        CWorld::Players[PlayerIndex].pPed->GetPedIntelligence()->"
                   "AddTaskDefault(new CTaskSimplePlayerOnFoot(), false);",
                   '        RncStoryEvent("player_created", PlayerIndex);'),
        ],
        "Control/script5.cpp": [
            _include("script.h", _PLATFORM),
            _after("    LargestNumberOfMissionScriptLocalVariables = ReadInt32FromScript(pCurrentProgramCounter);",
                   """    if (NumberOfMissionScripts < 0 || NumberOfMissionScripts > NUM_MULTI_SCRIPTS)
        psFatalErrorMessage("Too many entries in the mission directory.");"""),
        ],
        "Control/script6.cpp": [
            _include("script.h", _PLATFORM, _READER, _EVENT),
            ("        CTimer::Suspend();\n\n"
             "        SeekPosition = CTheScripts::MultiScriptArray[ScriptParams[0]].StartOfScriptIndex;",
             """        const int rncMission = ScriptParams[0];
        if (rncMission < 0 || rncMission >= CTheScripts::NumberOfMissionScripts)
            psFatalErrorMessage("Invalid mission script index.");
        CTimer::Suspend();

        SeekPosition = CTheScripts::MultiScriptArray[rncMission].StartOfScriptIndex;"""),
            ('            s_native id = CFileMgr::OpenFile("data\\\\script\\\\main.scm", "rb");\n'
             "            CFileMgr::Seek(id, SeekPosition, 0);\n"
             "            CFileMgr::Read(id, (char *)&CTheScripts::ScriptSpace[SIZE_MAIN_SCRIPT], SIZE_MISSION_SCRIPT);\n"
             "            CFileMgr::CloseFile(id);",
             """            UInt8 *rncSpace = &CTheScripts::ScriptSpace[SIZE_MAIN_SCRIPT];
            const int copied = RncStoryRead(rncMission, rncSpace, SIZE_MISSION_SCRIPT);
            if (copied <= 0 || copied > SIZE_MISSION_SCRIPT ||
                (UInt32)copied > CTheScripts::LargestMissionScriptSize ||
                (rncMission + 1 < CTheScripts::NumberOfMissionScripts &&
                 (UInt32)SeekPosition + (UInt32)copied !=
                     CTheScripts::MultiScriptArray[rncMission + 1].StartOfScriptIndex))
                psFatalErrorMessage("Cannot read the chapter's mission script.");
            for (int i = copied; i < SIZE_MISSION_SCRIPT; ++i)
                rncSpace[i] = 0;"""),
            ("            CGameLogic::ClearSkip(false);\n        }\n\n        CTimer::Resume();",
             """            CGameLogic::ClearSkip(false);
            RncStoryEvent("mission_started", rncMission);
        }

        CTimer::Resume();"""),
        ],
        "Control/script2.cpp": [
            ("            pPlayer->MakePlayerSafe(false, 10.0f);",
             """        {
            pPlayer->MakePlayerSafe(false, 10.0f);
            RncStoryEvent("player_control", ScriptParams[0]);
        }"""),
            _include("script.h", _EVENT),
        ],
        "Control/script3.cpp": [
            _include("script.h", _EVENT),
            _after("        CTheScripts::LastMissionPassedTime = CTimer::GetTimeInMilliseconds();",
                   '        RncStoryEvent("mission_passed", (int)CStats::GetStatValue(MISSIONS_PASSED));'),
        ],
        "Task/TaskCarAccessories.cpp": [
            _include("TaskCarAccessories.h", _EVENT),
            ("    return true;\n}\n\nCTaskSimpleCarGetOut::CTaskSimpleCarGetOut(",
             """    if (!m_bWarpingInToCar && pPed->IsPlayer() && pPed->m_nPedFlags.bInVehicle &&
        m_pTargetVehicle && m_pTargetVehicle->pDriver == pPed)
        RncStoryEvent("driver_entered", m_pTargetVehicle->GetModelIndex());
    return true;
}

CTaskSimpleCarGetOut::CTaskSimpleCarGetOut("""),
        ],
    }

    pending = {}
    for relative, edits in changes.items():
        path = game / relative
        original = path.read_bytes()
        newline = "\r\n" if b"\r\n" in original else "\n"
        text = original.decode("utf-8").replace("\r\n", "\n")
        for before, after in edits:
            if text.count(after) == 1:
                continue
            if after in text or text.count(before) != 1:
                raise ValueError(f"Unexpected reSA source at {relative}: {before.splitlines()[0].strip()}")
            text = text.replace(before, after)
        updated = text.replace("\n", newline).encode("utf-8")
        if updated != original:
            pending[path] = updated
    for path, data in pending.items():
        path.write_bytes(data)
