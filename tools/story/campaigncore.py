"""Native story checks. Run after scripts_classic/scripts_sa on disposable copies."""
from pathlib import Path


def _once(text, anchor, replacement):
    if text.count(anchor) != 1:
        raise ValueError(f"Unexpected campaign source at {anchor!r}")
    return text.replace(anchor, replacement)


def _between(text, start, stop, replacement):
    first = text.index(start)
    last = text.index(stop, first + len(start))
    return text[:first] + replacement + text[last:]


def _classic(key, files):
    stories = key == "openlcs"
    text = files["control/Script.cpp"]
    text = _once(text, '#include "common.h"', '''#include "common.h"
#include "CampaignCore.h"
#include <stdlib.h>
extern "C" unsigned RncStorySize(int);
extern "C" void RncStoryEvent(const char*, int);''')
    tag = 0 if key == "iii" else 109
    text = _once(text, "\tReadObjectNamesFromScript();", f"""\
    if (!rnc_campaign::Script{{ScriptSpace, RncStorySize(-1)}}.objects(
            {tag}, MAX_NUM_USED_OBJECTS, {str(stories).lower()})) {{
        RncStoryEvent("script_object_error", -1);
        exit(EXIT_FAILURE);
    }}
    ReadObjectNamesFromScript();""")
    if stories:
        text = _between(text, "void\nRecoverLCSWorldBuildingSwapState(void)",
                        "#ifdef MISSION_REPLAY", "void RncResetCampaignRecovery();\n\n")
        text = _once(text, "\tReadMultiScriptFileOffsetsFromScript();",
                     "\tReadMultiScriptFileOffsetsFromScript();\n\tRncResetCampaignRecovery();")
        text = _once(text, "\t\tretval = GenericLoad();\n\t\tRecoverLCSWorldBuildingSwapState();",
                     "\t\tretval = GenericLoad();")
    files["control/Script.cpp"] = text

    text = files["control/Script5.cpp"]
    if stories:
        text = _between(text, "namespace {\nstruct WorldDoorBinding", "bool CTheScripts::LoadAllScripts",
                        '#include "CampaignRecovery.inc"\n\n')
    define = "#define RNC_DYNAMIC_SCRIPT_SPACE\n" if stories else ""
    files["control/Script5.cpp"] = _once(text, "#undef SCRIPT_DATA_SIZE",
                                        define + '#include "CampaignRestore.inc"\n#undef SCRIPT_DATA_SIZE')

    text = files["save/GenericGameStorage.cpp"]
    if key != "iii":
        anchor = "\tif (!ReadInSizeofSaveFileBuffer(file, size))\n\t\treturn false;\n\tsize = align4bytes(size);"
        text = _once(text, anchor, """\
    if (!ReadInSizeofSaveFileBuffer(file, size))
        return false;
    if (size > sizeof(work_buff) || size < SIZE_OF_SIMPLEVARS) {
        PcSaveHelper.nErrorCode = SAVESTATUS_ERR_LOAD_READ;
        CloseFile(file);
        return false;
    }
    size = align4bytes(size);""")
        text = _once(text, "\n\tReadDataFromFile(file, work_buff, size);",
                     "\n\tif (!ReadDataFromFile(file, work_buff, size)) return false;")
        anchor = "\tsize = align4bytes(size);\\\n\tif (!ReadDataFromFile(file, work_buff, size))"
        text = _once(text, anchor,
                     "\tif (size > sizeof(work_buff)) { CloseFile(file); return false; }\\\n" + anchor)
    text = _once(text, r'ReadDataFromBlock("Loading Scripts \n", CTheScripts::LoadAllScripts);', """\
{
        extern bool RncRestoreCampaign(uint8*, uint32);
        const uint32 consumed = uint32(buf - work_buff);
        uint32 scriptBytes = 0;
        if (consumed <= size && size-consumed >= sizeof(scriptBytes)) {
            ReadDataFromBufferPointer(buf, scriptBytes);
        }
        if (!scriptBytes || scriptBytes > size-consumed-sizeof(scriptBytes) ||
            !RncRestoreCampaign(buf, scriptBytes)) {
            PcSaveHelper.nErrorCode = SAVESTATUS_ERR_LOAD_READ;
            CloseFile(file);
            return false;
        }
    }""")
    if stories:
        anchor = "\tCTheScripts::RebindWorldDoorScriptHandles(true);"
        text = _once(text, anchor, anchor + "\n\tRecoverLCSWorldBuildingSwapState();")
    files["save/GenericGameStorage.cpp"] = text

    if key == "iii":
        for name, anchor, event in (
            ("control/Script6.cpp", "CTheScripts::bAlreadyRunningAMissionScript = true;",
             'RncStoryEvent("mission_started", ScriptParams[0]);'),
            ("control/Script3.cpp", "++CStats::MissionsPassed;",
             'RncStoryEvent("mission_passed", CStats::MissionsPassed);'),
        ):
            files[name] = ('extern "C" void RncStoryEvent(const char*, int);\n' +
                           _once(files[name], anchor, anchor + "\n\t\t" + event))

    # A shorter mission must never inherit bytes left by the previous overlay.
    if key != "iii":
        base = "CTheScripts::MainScriptSize" if stories else "SIZE_MAIN_SCRIPT"
        capacity = "CTheScripts::LargestMissionScriptSize" if stories else "SIZE_MISSION_SCRIPT"
        for name in ("control/Script6.cpp", "control/ScriptDebug.cpp"):
            anchor = "RncStoryFailure(rncMission);"
            files[name] = _once(files[name], anchor, anchor + f"""
        memset(&CTheScripts::ScriptSpace[{base}] + rncSize, 0, {capacity} - rncSize);""")


def _extended(files):
    text = files["Control/script.cpp"]
    text = _once(text, '#include "script.h"', '#include "script.h"\n#include "CampaignCore.h"')
    text = _once(text, "    ReadObjectNamesFromScript();", """\
    const rnc_campaign::Script mounted = {ScriptSpace, unsigned(rncMainBytes)};
    if (!CGame::bMissionPackGame && !mounted.objects('s', NUM_USED_OBJECTS, false))
        psFatalErrorMessage("Invalid campaign object directory.");
    ReadObjectNamesFromScript();""")
    text = _once(text, "        StreamedScripts.ReadStreamedScriptData();", """\
        if (LargestNumberOfMissionScriptLocalVariables > NUM_MISSION_LOCAL_VARIABLES)
            psFatalErrorMessage("The campaign exceeds the mission locals buffer.");
        StreamedScripts.ReadStreamedScriptData();""")
    anchor = "    Int32 *pLocals = pNewScript->Locals;"
    text = _once(text, anchor, """\
    if (!pNewScript) psFatalErrorMessage("Missing script parameter destination.");
    Int32 *pLocals = pNewScript->Locals;""")
    start = text.index("void CRunningScript::ReadParametersForNewlyStartedScript(")
    end = text.index("\n}", start)
    anchor = "        switch (ArgType)"
    files["Control/script.cpp"] = text[:start] + _once(text[start:end], anchor, """\
        if (pLocals == pNewScript->Locals + NUM_LOCAL_VARIABLES)
            psFatalErrorMessage("Too many arguments for script locals.");
        switch (ArgType)""") + text[end:]

    # Native PC saves store both the global segment length and the mission
    # directory shape. The port originally discarded the latter five fields.
    name = "SaveLoad/savegame_overlay.cpp"
    text = _once(files[name], '#include "../Control/script.h"',
                 '#include "../Control/script.h"\n#include "CampaignCore.h"')
    text = _once(text, "    Int16 TempInt16;\n    Int32 TempInt32;",
                 "    UInt8 campaignHeader[8], campaignDirectory[16];")
    anchor = "    if (NumberOfBytesForGlobalVariables < 0 || (UInt32)NumberOfBytesForGlobalVariables > MainScriptSize)"
    text = _once(text, anchor, """\
    memcpy(campaignHeader, ScriptSpace, sizeof(campaignHeader));
    if (NumberOfBytesForGlobalVariables < 0 || (UInt32)NumberOfBytesForGlobalVariables > MainScriptSize ||
        (!CGame::bMissionPackGame &&
         (UInt32)NumberOfBytesForGlobalVariables != rnc_campaign::u32(campaignHeader+3)))""")
    anchor = "    CGenericGameStorage::LoadDataFromWorkBuffer(&ScriptSpace[ScriptSpaceIndex], BytesToLoad);"
    text = _once(text, anchor, anchor + """
    if (!CGame::bMissionPackGame && memcmp(campaignHeader, ScriptSpace, sizeof(campaignHeader))) {
        CGenericGameStorage::SetStorageFailed(true);
        return;
    }""")
    files[name] = _between(text, "    // the script sizes stay those of the loaded script file",
                           "    NumberOfActiveScripts = 0;", """\
    CGenericGameStorage::LoadDataFromWorkBuffer(campaignDirectory, sizeof(campaignDirectory));
    if (!CGame::bMissionPackGame &&
        (rnc_campaign::u32(campaignDirectory) != MainScriptSize ||
         rnc_campaign::u32(campaignDirectory+4) != LargestMissionScriptSize ||
         rnc_campaign::u16(campaignDirectory+8) != unsigned(NumberOfMissionScripts) ||
         rnc_campaign::u16(campaignDirectory+10) != unsigned(NumberOfExclusiveMissionScripts) ||
         rnc_campaign::u32(campaignDirectory+12) != LargestNumberOfMissionScriptLocalVariables)) {
        CGenericGameStorage::SetStorageFailed(true);
        return;
    }

""")

    text = files["Core/FileLoader_overlay.cpp"]
    text = _once(text, '#include "../Control/script.h"', '''#include "../Control/script.h"
#include "../skeleton/platform.h"
#include "CampaignCore.h"
extern rnc_campaign::Extent RncStreamFiles[];''')
    text = _once(text, "        while (numEntries--)\n        {\n            CFileMgr::Read(fid, (char *)&info, sizeof(info));",
                 """\
        if (numEntries < 0 || numEntries > (INT32_MAX-8)/int(sizeof(info)))
            psFatalErrorMessage("Invalid streaming directory count.");
        const unsigned directoryBytes = 8 + unsigned(numEntries)*sizeof(info);
        while (numEntries--)
        {
            if (CFileMgr::Read(fid, (char *)&info, sizeof(info)) != sizeof(info))
                psFatalErrorMessage("Incomplete streaming directory.");""")
    anchor = "                index = CTheScripts::StreamedScripts.RegisterScript(info.name) + RESOURCE_ID_SCM;"
    text = _once(text, anchor, """\
                const int slot = CTheScripts::StreamedScripts.RegisterScript(info.name);
                const int length = CFileMgr::GetTotalSize(fid);
                const int cursor = CFileMgr::Tell(fid);
                rnc_campaign::Extent& row = RncStreamFiles[slot];
                row.image = imgIndex;
                row.start = info.posn;
                row.sectors = info.size;
                if (memcmp(tag, "VER2", 4) || length <= 0 || cursor < 0 || info.realSize ||
                    !row.fits((directoryBytes+CDSTREAM_SECTOR_SIZE-1)/CDSTREAM_SECTOR_SIZE,
                              length/CDSTREAM_SECTOR_SIZE, RncStreamFiles, slot) ||
                    CFileMgr::Seek(fid, int(row.start*CDSTREAM_SECTOR_SIZE), SEEK_SET) ||
                    CFileMgr::Read(fid, (char*)row.prefix, sizeof(row.prefix)) != sizeof(row.prefix) ||
                    CFileMgr::Seek(fid, cursor, SEEK_SET))
                    psFatalErrorMessage("Invalid streamed campaign script extent.");
                index = slot + RESOURCE_ID_SCM;""")
    files["Core/FileLoader_overlay.cpp"] = text

    text = files["Control/script11.cpp"]
    text = _once(text, '#include "script.h"', '''#include "script.h"
#include "../skeleton/platform.h"
#include "CampaignCore.h"
extern "C" void RncStoryEvent(const char*, int);''')
    anchor = "int32 CStreamedScripts::RegisterScript(const char *pName)\n{"
    text = _once(text, anchor, "rnc_campaign::Extent RncStreamFiles[NUM_STREAMED_SCRIPTS];\n" + anchor + """
    if (!pName || !*pName || strlen(pName) >= STREAMED_SCRIPT_NAME_LENGTH ||
        NumberOfStreamedScripts >= NUM_STREAMED_SCRIPTS || FindStreamedScriptQuiet(pName) >= 0)
        psFatalErrorMessage("Invalid or duplicate streamed campaign script.");""")
    text = _between(text, "void CStreamedScripts::ReadStreamedScriptData()",
                    "Int16 CStreamedScripts::GetProperIndexFromIndexUsedByScript", """\
struct RncFindStream {
    CStreamedScripts* scripts;
    explicit RncFindStream(CStreamedScripts* s) : scripts(s) {}
    int operator()(const char* name) const { return scripts->FindStreamedScriptQuiet(name); }
};
struct RncReadStream {
    RwStream* stream;
    explicit RncReadStream(RwStream* s) : stream(s) {}
    unsigned operator()(UInt8* dest, unsigned n) const { return RwStreamRead(stream, dest, n); }
};
void CStreamedScripts::ReadStreamedScriptData()
{
    rnc_campaign::Stream bindings[NUM_STREAMED_SCRIPTS];
    unsigned maximum;
    const rnc_campaign::Script mounted = {CTheScripts::ScriptSpace, CTheScripts::MainScriptSize};
    if (!rnc_campaign::streams(mounted, RncStreamFiles, NumberOfStreamedScripts,
                               RncFindStream(this), bindings, maximum))
        psFatalErrorMessage("Campaign and streamed script archive do not match.");
    SizeOfLargestStreamedScript = maximum;
    for (unsigned i=0; i<NumberOfStreamedScripts; ++i) {
        ScriptStructures[i].SizeInBytes = bindings[i].bytes;
        ScriptStructures[i].IndexUsedByScriptFile = bindings[i].index;
    }
    RncStoryEvent("streams_bound", NumberOfStreamedScripts);
}

""")
    text = _once(text, "    Int16 streamed_index;\n\n    for (streamed_index = 0;",
                 """\
    if (IndexFromScriptFile < 0 || IndexFromScriptFile >= NumberOfStreamedScripts)
        psFatalErrorMessage("Invalid streamed script ID.");
    Int16 streamed_index;

    for (streamed_index = 0;""")
    text = _once(text, "    pStartOfStreamedScript = GetPointerToStreamedScriptMemory(StreamedScriptIndex);",
                 """\
    if (StreamedScriptIndex < 0 || StreamedScriptIndex >= NumberOfStreamedScripts)
        return NULL;
    pStartOfStreamedScript = GetPointerToStreamedScriptMemory(StreamedScriptIndex);""")
    text = _between(text, '    if (!CTheScripts::CheckStreamedScriptVersion(pStream, "UnKown"))',
                    "\n}", """\
    if (!pStream || StreamedScriptIndex < 0 || StreamedScriptIndex >= NumberOfStreamedScripts)
        return false;
    streamed_script_struct& script = ScriptStructures[StreamedScriptIndex];
    if (script.SizeInBytes <= 0 || unsigned(script.SizeInBytes) > SizeOfLargestStreamedScript ||
        script.pStreamedScriptMemory) return false;
    UInt8* bytes = new (std::nothrow) UInt8[script.SizeInBytes];
    if (!rnc_campaign::payload(bytes, unsigned(script.SizeInBytes), RncReadStream(pStream),
                               RncStreamFiles[StreamedScriptIndex].prefix)) {
        delete[] bytes;
        return false;
    }
    script.pStreamedScriptMemory = bytes;
    RncStoryEvent("stream_loaded", script.IndexUsedByScriptFile);
    return true;""")
    marker = "        pNewOne->bIsThisAStreamedScript = TRUE;"
    files["Control/script11.cpp"] = _once(text, marker, marker + """
        RncStoryEvent("stream_started", ScriptStructures[StreamedScriptIndex].IndexUsedByScriptFile);""")

    # A streamed start can race a pending request. Resume on the original
    # command before consuming variable-length arguments, as for a full VM.
    name = "Control/script12.cpp"
    anchor = "    case COMMAND_START_NEW_STREAMED_SCRIPT:\n    {"
    text = _once(files[name], anchor, anchor + """
        UInt8* const commandStart = PCPointer - sizeof(Int16);""")
    anchor = "        pNewOne = CTheScripts::StreamedScripts.StartNewStreamedScript(ScriptParams[0]);"
    files[name] = _once(text, anchor, anchor + """
        if (!pNewOne) {
            CStreaming::RequestScript(ScriptParams[0], STRFLAG_MISSION_REQUIRED);
            PCPointer = commandStart;
            return 1;
        }""")
    name = "Control/script10.cpp"
    anchor = "    pNewOne->ScriptBrainType = ScriptBrainArray[ScriptBrainIndex].TypeOfBrain;"
    files[name] = _once(files[name], anchor, "    if (!pNewOne) return;\n" + anchor)

    name = "Renderer/streaming.cpp"
    files[name] = _once(files[name],
        "        CTheScripts::StreamedScripts.LoadStreamedScript(pStream, index - RESOURCE_ID_SCM);",
        """\
        if (!CTheScripts::StreamedScripts.LoadStreamedScript(pStream, index - RESOURCE_ID_SCM)) {
            RemoveModel(index);
            if (RequestAgainAfterFailure(index))
                RequestModel(index, ms_aInfoForModel[index].GetFlags());
            RwStreamClose(pStream, &memInfo);
            return false;
        }""")


def patch(key: str, root: Path):
    if key not in ("iii", "vc", "openlcs", "sa"):
        raise ValueError(f"Unsupported chapter interpreter {key}")
    folder = root / "src"
    if key == "sa":
        folder /= "Game"
        names = ["Control/script.cpp", "Control/script10.cpp", "Control/script11.cpp",
                 "Control/script12.cpp", "Core/FileLoader_overlay.cpp",
                 "Renderer/streaming.cpp", "SaveLoad/savegame_overlay.cpp"]
    else:
        names = ["control/Script.cpp", "control/Script5.cpp", "save/GenericGameStorage.cpp"]
        names.extend(["control/Script6.cpp", "control/Script3.cpp" if key == "iii" else "control/ScriptDebug.cpp"])
    raw = {name: (folder/name).read_bytes() for name in names}
    files = {name: data.decode("latin1").replace("\r\n", "\n") for name, data in raw.items()}
    if key == "sa":
        _extended(files)
    else:
        _classic(key, files)
    for name, text in files.items():
        ending = "\r\n" if b"\r\n" in raw[name] else "\n"
        (folder/name).write_bytes(text.replace("\n", ending).encode("latin1"))
