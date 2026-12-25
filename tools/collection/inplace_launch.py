"""Read classic game files in place and keep control in race-n-chase.ini."""
from pathlib import Path

from tools.collection.prepare_re3 import replace_once

SOURCE = Path(__file__).resolve().parents[2] / "src/mod_api"


def patch(engine):
    extras = engine / "src/extras"
    for name in ("GameDataPath.cpp", "GameDataPath.h"):
        (extras / name).write_bytes((SOURCE / name).read_bytes())

    files = engine / "src/core/FileMgr.cpp"
    text = files.read_text(encoding="latin-1")
    if "GameDataPath.h" not in text:
        text = '#include "GameDataPath.h"\n' + text
        text = replace_once(
            text,
            "const auto worldFile=worldReadMode ? Gta2kUpstateFile(filename) : std::string(filename);\n"
            "\tmyfiles[fd].file = fcaseopen(worldFile.c_str(), realmode);",
            "const auto worldFile=worldReadMode ? Gta2kUpstateFile(filename) : std::string(filename);\n"
            "\tmyfiles[fd].file = fcaseopen(Re3GameDataPath(worldFile.c_str(), worldReadMode), realmode);",
        )
        files.write_text(text, encoding="latin-1")

    stream = engine / "src/core/CdStream.cpp"
    text = stream.read_text(encoding="latin-1")
    if "GameDataPath.h" not in text:
        text = '#include "GameDataPath.h"\n' + text
        text = replace_once(
            text,
            "gImgFiles[gNumImages] = CreateFile(ModLoader_GetCdStreamPath_Unsafe(path),",
            "gImgFiles[gNumImages] = CreateFile(Re3GameDataPath(ModLoader_GetCdStreamPath_Unsafe(path), true),",
        )
        stream.write_text(text, encoding="latin-1")
    text = stream.read_text(encoding="latin-1")
    if "gImgFiles[gNumImages] == INVALID_HANDLE_VALUE" not in text:
        text = replace_once(
            text,
            "	if ( gImgFiles[gNumImages] == NULL )\n		return false;",
            "	if ( gImgFiles[gNumImages] == NULL || gImgFiles[gNumImages] == INVALID_HANDLE_VALUE )\n		return false;",
        )
        stream.write_text(text, encoding="latin-1")

    loader = engine / "src/extras/modloader.cpp"
    text = loader.read_text(encoding="latin-1")
    if "GameDataPath.h" not in text:
        text = '#include "GameDataPath.h"\n' + text
        text = replace_once(
            text,
            "        return modloader_re3_share.callback_table->GetCdStreamPath_Unsafe(filepath);\n    return filepath;",
            "        return Re3GameDataPath(modloader_re3_share.callback_table->GetCdStreamPath_Unsafe(filepath), true);\n"
            "    return Re3GameDataPath(filepath, true);",
        )
        text = replace_once(
            text,
            "        return modloader_re3_share.callback_table->GetCdDirectoryPath_Unsafe(filepath);\n	return filepath;",
            "        return Re3GameDataPath(modloader_re3_share.callback_table->GetCdDirectoryPath_Unsafe(filepath), true);\n"
            "	return Re3GameDataPath(filepath, true);",
        )
        loader.write_text(text, encoding="latin-1")

    settings = engine / "src/core/re3.cpp"
    text = settings.read_text(encoding="latin-1")
    if "race-n-chase.ini" not in text:
        text = '#include "GameDataPath.h"\n' + text
        text = text.replace('mINI::INIFile featuresIni("features.ini");',
                            'mINI::INIFile featuresIni(Re3ControlIniPath());')
        settings.write_text(text, encoding="latin-1")

    win = engine / "src/skel/win/win.cpp"
    text = win.read_text(encoding="latin-1")
    if "Re3UserFilesFolder" not in text:
        text = '#include "GameDataPath.h"\n' + text
        text = replace_once(
            text,
            '\tstrcpy(szUserFiles, "userfiles");\n#else\n\tstrcpy(szUserFiles, "userfiles");\n#endif',
            '\tstrcpy(szUserFiles, Re3UserFilesFolder());\n#else\n\tstrcpy(szUserFiles, Re3UserFilesFolder());\n#endif',
        )
        win.write_text(text, encoding="latin-1")
    if "Re3LoadControlSettings" not in text:
        text = win.read_text(encoding="latin-1")
        text = replace_once(
            text,
            "static int RunGame(HINSTANCE instance, CMDSTR cmdLine, int cmdShow)\n{\n",
            "static int RunGame(HINSTANCE instance, CMDSTR cmdLine, int cmdShow)\n{\n"
            "\tRe3LoadControlSettings();\n",
        )
        win.write_text(text, encoding="latin-1")

    resource = engine / "src/skel/win/win.rc"
    text = resource.read_text(encoding="latin-1")
    text = text.replace('VALUE "ProductName", "Liberty Extended"',
                        'VALUE "ProductName", "Race\'n\'Chase"')
    if 'VALUE "FileDescription"' not in text:
        text = text.replace('VALUE "FileVersion", "2.0.0.0"',
                            'VALUE "FileDescription", "Race\'n\'Chase"\n'
                            '            VALUE "FileVersion", "2.0.0.0"')
    resource.write_text(text, encoding="latin-1")

    stream = engine / "vendor/librw/src/base.cpp"
    text = stream.read_text(encoding="latin-1")
    if "Re3GameDataPath" not in text:
        text = replace_once(
            text,
            "\tthis->file = fopen(path, mode);",
            "\textern const char* Re3GameDataPath(const char*, bool);\n"
            "\tconst bool reading = mode && mode[0] == 'r' && !strchr(mode, '+');\n"
            "\tthis->file = fopen(reading ? Re3GameDataPath(path, true) : path, mode);",
        )
        stream.write_text(text, encoding="latin-1")

    audio = engine / "src/audio/oal/stream.cpp"
    text = audio.read_text(encoding="latin-1")
    if "Re3Fopen" not in text:
        text = '#include "GameDataPath.h"\n' + text
        text = text.replace('fopen(path, "rb")', 'Re3Fopen(path, "rb")')
        audio.write_text(text, encoding="latin-1")
    text = audio.read_text(encoding="latin-1")
    if "filename=Re3GameDataPath(filename, true);" not in text:
        text = replace_once(
            text,
            "    const auto selected=Gta2kUpstateFile(filename);filename=selected.c_str();\n",
            "    const auto selected=Gta2kUpstateFile(filename);filename=selected.c_str();\n"
            "    filename=Re3GameDataPath(filename, true);\n",
        )
        text = text.replace("mpg123_open(track, path)",
                            "mpg123_open(track, Re3GameDataPath(path, true))")
        text = text.replace("sf_open(path, SFM_READ, &m_soundInfo)",
                            "sf_open(Re3GameDataPath(path, true), SFM_READ, &m_soundInfo)")
        audio.write_text(text, encoding="latin-1")

    txd = engine / "src/rw/TxdStore.cpp"
    text = txd.read_text(encoding="latin-1")
    if "if(def && def->texDict)" not in text:
        text = replace_once(
            text,
            "CTxdStore::SetCurrentTxd(int slot)\n{\n	RwTexDictionarySetCurrent(GetSlot(slot)->texDict);\n}",
            "CTxdStore::SetCurrentTxd(int slot)\n{\n"
            "	TxdDef *def = slot >= 0 ? GetSlot(slot) : nil;\n"
            "	if(def && def->texDict)\n"
            "		RwTexDictionarySetCurrent(def->texDict);\n}",
        )
        txd.write_text(text, encoding="latin-1")

    vehicles = engine / "src/modelinfo/VehicleModelInfo.cpp"
    text = vehicles.read_text(encoding="latin-1")
    if "if(ms_pEnvironmentMaps[i])\n\t\t\tRwTextureSetFilterMode" not in text:
        text = replace_once(
            text,
            "		ms_pEnvironmentMaps[i] = RwTextureRead(texnames[i], nil);\n"
            "		RwTextureSetFilterMode(ms_pEnvironmentMaps[i], rwFILTERLINEAR);",
            "		ms_pEnvironmentMaps[i] = RwTextureRead(texnames[i], nil);\n"
            "		if(ms_pEnvironmentMaps[i])\n"
            "			RwTextureSetFilterMode(ms_pEnvironmentMaps[i], rwFILTERLINEAR);",
        )
        text = replace_once(
            text,
            "		gpWhiteTexture = RwTextureRead(\"white\", nil);\n"
            "		RwTextureGetName(gpWhiteTexture)[0] = '@';\n"
            "		RwTextureSetFilterMode(gpWhiteTexture, rwFILTERLINEAR);",
            "		gpWhiteTexture = RwTextureRead(\"white\", nil);\n"
            "		if(gpWhiteTexture){\n"
            "			RwTextureGetName(gpWhiteTexture)[0] = '@';\n"
            "			RwTextureSetFilterMode(gpWhiteTexture, rwFILTERLINEAR);\n"
            "		}",
        )
        vehicles.write_text(text, encoding="latin-1")

    platform = engine / "src/skel/crossplatform.h"
    text = platform.read_text(encoding="latin-1")
    if "Re3Fcaseopen" not in text:
        text = replace_once(
            text,
            '#define fcaseopen fopen\n',
            '#include <stdio.h>\n'
            'FILE* Re3Fcaseopen(const char* filename, const char* mode);\n'
            '#define fcaseopen Re3Fcaseopen\n',
        )
        platform.write_text(text, encoding="latin-1")

    anims = engine / "src/animation/AnimManager.cpp"
    text = anims.read_text(encoding="latin-1")
    if "LoadAllRequestedModels(false)" not in text:
        if '#include "Streaming.h"' not in text:
            text = replace_once(text, '#include "AnimManager.h"\n', '#include "AnimManager.h"\n#include "Streaming.h"\n')
        text = replace_once(
            text,
            "		CBaseModelInfo *mi = CModelInfo::GetModelInfo(ms_aAnimAssocDefinitions[i].modelIndex);\n"
            "		RpClump *clump = (RpClump*)mi->CreateInstance();\n"
            "		RpAnimBlendClumpInit(clump);",
            "		CBaseModelInfo *mi = CModelInfo::GetModelInfo(ms_aAnimAssocDefinitions[i].modelIndex);\n"
            "		if(mi == nil)\n"
            "			continue;\n"
            "		if(mi->GetRwObject() == nil){\n"
            "			CStreaming::RequestModel(ms_aAnimAssocDefinitions[i].modelIndex, STREAMFLAGS_DONT_REMOVE);\n"
            "			CStreaming::LoadAllRequestedModels(false);\n"
            "		}\n"
            "		RpClump *clump = (RpClump*)mi->CreateInstance();\n"
            "		if(clump == nil)\n"
            "			continue;\n"
            "		RpAnimBlendClumpInit(clump);",
        )
        anims.write_text(text, encoding="latin-1")

    clumps = engine / "src/modelinfo/ClumpModelInfo.cpp"
    text = clumps.read_text(encoding="latin-1")
    if "if(!clone)\n		return nil;" not in text:
        text = replace_once(
            text,
            "	if(!clone)clone=Re3CharacterCloneCutscene(m_clump, GetModelName());\n"
            "	if(clone)CVisibilityPlugins::SetClumpModelInfo(clone, this);\n",
            "	if(!clone)clone=Re3CharacterCloneCutscene(m_clump, GetModelName());\n"
            "	if(!clone)\n"
            "		clone = RpClumpClone(m_clump);\n"
            "	if(!clone)\n"
            "		return nil;\n"
            "	CVisibilityPlugins::SetClumpModelInfo(clone, this);\n",
        )
        clumps.write_text(text, encoding="latin-1")

    audio_oal = engine / "src/audio/sampman_oal.cpp"
    text = audio_oal.read_text(encoding="latin-1")
    if "Re3Fopen" not in text:
        text = '#include "GameDataPath.h"\n' + text
        text = text.replace('fopen(candidate,"rb")', 'Re3Fopen(candidate,"rb")')
        audio_oal.write_text(text, encoding="latin-1")

    peds = engine / "src/peds/PedAI.cpp"
    text = peds.read_text(encoding="latin-1")
    if "enterAnim->hierarchy" not in text:
        text = replace_once(
            text,
            "	CAnimBlendHierarchy *enterAssoc = CAnimManager::GetAnimAssociation(ASSOCGRP_STD, ANIM_STD_JACKEDCAR_LHS)->hierarchy;\n"
            "	CAnimBlendSequence *seq = enterAssoc->sequences;",
            "	CAnimBlendAssociation *enterAnim = CAnimManager::GetAnimAssociation(ASSOCGRP_STD, ANIM_STD_JACKEDCAR_LHS);\n"
            "	if(enterAnim == nil || enterAnim->hierarchy == nil)\n"
            "		return;\n"
            "	CAnimBlendHierarchy *enterAssoc = enterAnim->hierarchy;\n"
            "	CAnimBlendSequence *seq = enterAssoc->sequences;",
        )
        peds.write_text(text, encoding="latin-1")

    patch_modloader_cd_paths(engine.parent / "modloader")


def patch_modloader_cd_paths(loader):
    backend = loader / "src/plugins/gta3/std.stream/backend.cpp"
    text = backend.read_text(encoding="latin-1")
    if "return Re3ResolveCdPath(filepath_);" in text:
        return
    helper = r'''
// Classic keeps empty models/anim folders beside the player. Mod Loader opens
// gta3.dir with a relative name, so a missing local archive must fall back to
// DataPath from race-n-chase.ini.
static bool Re3CdFileExists(const char* path)
{
    if(!path || !path[0]) return false;
    const DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

static const char* Re3ResolveCdPath(const char* path)
{
    if(Re3CdFileExists(path)) return path;
    char exe[MAX_PATH]{};
    if(!GetModuleFileNameA(nullptr, exe, MAX_PATH)) return path;
    char* slash = strrchr(exe, '\\');
    if(!slash) return path;
    *slash = 0;
    char ini[MAX_PATH]{};
    char data[MAX_PATH]{};
    std::snprintf(ini, MAX_PATH, "%s\\race-n-chase.ini", exe);
    const DWORD length = GetEnvironmentVariableA("GTA_COLLECTION_ORIGINAL", data, MAX_PATH);
    if(!length || length >= MAX_PATH)
        GetPrivateProfileStringA("Game", "DataPath", "", data, MAX_PATH, ini);
    if(!data[0]) return path;
    const char* relative = path;
    if(path[1] == ':' || path[0] == '\\' || path[0] == '/'){
        char cwd[MAX_PATH]{};
        GetCurrentDirectoryA(MAX_PATH, cwd);
        const size_t root = std::strlen(cwd);
        if(_strnicmp(path, cwd, root) == 0 && (path[root] == '\\' || path[root] == '/'))
            relative = path + root + 1;
        else
            return path;
    }
    static thread_local char resolved[MAX_PATH]{};
    std::snprintf(resolved, MAX_PATH, "%s\\%s", data, relative);
    for(char* cursor = resolved; *cursor; ++cursor)
        if(*cursor == '/') *cursor = '\\';
    return Re3CdFileExists(resolved) ? resolved : path;
}

'''
    text = text.replace(
        "const char* CAbstractStreaming::GetCdStreamPath(const char* filepath_)\n",
        helper + "const char* CAbstractStreaming::GetCdStreamPath(const char* filepath_)\n",
        1,
    )
    text = text.replace(
        "        return filepath_;\n    }\n\n    // It's abstract, ignore name but actually have a valid openable name\n    return modloader::szNullFile;\n}",
        "        return Re3ResolveCdPath(filepath_);\n    }\n\n    // It's abstract, ignore name but actually have a valid openable name\n    return modloader::szNullFile;\n}",
        1,
    )
    if "return Re3ResolveCdPath(filepath_);" not in text or "static const char* Re3ResolveCdPath" not in text:
        raise ValueError("Mod Loader CD path resolver was not applied")
    backend.write_text(text, encoding="latin-1")

