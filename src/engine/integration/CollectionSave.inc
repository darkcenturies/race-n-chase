#include "main.h"
#include "Script.h"
#include "SaveLayout.h"

// These counts drive native loops and pool allocation. Check them before
// either the menu or the loader accepts a file, even if its checksum matches.
static bool CollectionRecord(unsigned index, const uint8 *data, uint32 length, bool expanded)
{
    if (!gta2k_save::ValidBlock(index, data, length, expanded)) return false;
    if (index >= 20) return true;
    using gta2k_save::Word;
    const uint32 size = Word(data);
    switch (index) {
    case 0: {
        const auto script = data + gta2k_save::SimpleVariablesSize(data, length) + 4;
        const uint32 bytes = Word(script - 4);
        // Script5.cpp writes the SCR header, three lengths, variable space,
        // 968 bytes of script state and up to 128 compatible running scripts.
        if (bytes < 988 || Word(data + 0x44) >= NUM_LEVELS) return false;
        const uint32 vars = Word(script + 8);
        if (vars > bytes - 988 || Word(script + 12 + vars) != 968) return false;
        const uint32 count = Word(script + 16 + vars + 968);
        if (count > MAX_NUM_SCRIPTS || bytes != 988 + vars + count * 136) return false;
        // GTA 2000 has its own mission startup handling. Classic III restores
        // the main script but never the streamed mission code.
        if (expanded) return true;
        // COMPATIBLE_SAVES stores the IP after two links and an eight-byte name.
        const auto threads = script + 988 + vars;
        for (uint32 i = 0; i < count; ++i)
            if (Word(threads + i * 136 + 16) >= SIZE_MAIN_SCRIPT) return false;
        return true;
    }
    case 1: return size == 1566 && Word(data + 4) == 1; // One playable ped.
    case 2: return size == (expanded ? 7724u : 5484u);
    case 4: return size >= 4 && (size - 4) % 84 == 0 &&
                   Word(data + 4) == (size - 4) / 84 && (expanded || Word(data + 4) <= 450);
    case 7: return size == (expanded ? 19684u : 9492u);
    case 8: return size == (expanded ? 26008u : 2608u);
    case 11: return size == (expanded ? 20128u : 10100u);
    case 15: return size >= 12 && Word(data + 12) <= 256 && size == 12 + Word(data + 12) * 24;
    default: return true;
    }
}

// The PC format counts aligned payload bytes only. The checksum also covers
// the four-byte record lengths, but never the checksum word itself.
bool CollectionVerifySave(int file, eLevelName *level)
{
    const bool expanded = Gta2kWorldEnabled();
    uint32 remaining = align4bytes(Gta2kUpstateSaveBytes() - sizeof(uint32));
    uint32 sum = 0;
    unsigned index = 0;
    while (remaining && index < 40) {
        uint32 size = 0;
        if (CFileMgr::Read(file, (char*)&size, sizeof(size)) != sizeof(size) ||
            !size || size % 4 || size > remaining || size > sizeof(work_buff) ||
            CFileMgr::Read(file, (char*)work_buff, size) != size ||
            !CollectionRecord(index, work_buff, size, expanded))
            return false;
        if (index == 0 && level)
            memcpy(level, work_buff + 0x44, sizeof(*level));
        for (unsigned i = 0; i < sizeof(size); ++i) sum += ((uint8*)&size)[i];
        for (uint32 i = 0; i < size; ++i) sum += work_buff[i];
        remaining -= size;
        ++index;
    }
    uint32 stored = 0;
    char extra;
    return !remaining && index >= 20 &&
        CFileMgr::Read(file, (char*)&stored, sizeof(stored)) == sizeof(stored) &&
        stored == sum && CFileMgr::Read(file, &extra, 1) == 0 &&
        CFileMgr::GetErrorReadWrite(file); // Pinned FileMgr reports feof, not ferror.
}

static bool VerifySlot(const char *path, eLevelName *level)
{
    int file = CFileMgr::OpenFile(path, "rb");
    if (!file) return false;
    const bool valid = CollectionVerifySave(file, level);
    return CFileMgr::CloseFile(file) == 0 && valid;
}

void C_PcSave::SetSaveDirectory(const char *path)
{
    // All consumers, including the smaller LoadFileName, need room for "9.b".
    int n = snprintf(DefaultPCSaveFileName, sizeof(DefaultPCSaveFileName), "%s\\GTA3sf", path);
    if (n < 0 || size_t(n) + 3 >= sizeof(LoadFileName)) DefaultPCSaveFileName[0] = 0;
}

static bool SlotPath(int32 slot, char *path)
{
    if (!DefaultPCSaveFileName[0] || slot < 0 || slot > SLOT_COUNT) return false;
    // SLOT_COUNT itself is the mission replay slot, outside the menu arrays.
    int n = snprintf(path, sizeof(LoadFileName), "%s%i.b", DefaultPCSaveFileName, slot + 1);
    return n > 0 && size_t(n) < sizeof(LoadFileName);
}

void MakeValidSaveName(int32 slot)
{
    if (!SlotPath(slot, ValidSaveName)) ValidSaveName[0] = 0;
}

bool CheckDataNotCorrupt(int32 slot, char *name)
{
    char path[sizeof(LoadFileName)];
    eLevelName level = LEVEL_GENERIC;
    if (!SlotPath(slot, path) || !VerifySlot(path, &level)) return false;
    strcpy(name, path);
    m_LevelToLoad = level;
    return true;
}

bool C_PcSave::DeleteSlot(int32 slot)
{
    char path[sizeof(LoadFileName)];
    if (slot >= SLOT_COUNT || !SlotPath(slot, path) || !DeleteFileA(path)) {
        nErrorCode = SAVESTATUS_DELETEFAILED8;
        return false;
    }
    SlotSaveDate[slot][0] = 0;
    nErrorCode = SAVESTATUS_SUCCESSFUL;
    return true;
}

// GenericSave emits records serially through the shared work buffer.
static unsigned outputRecord;

bool C_PcSave::SaveSlot(int32 slot)
{
    MakeValidSaveName(slot);
    nErrorCode = SAVESTATUS_ERR_SAVE_CREATE;
    if (!ValidSaveName[0]) return false;
    // A forced save during a streamed mission cannot resume on restart.
    // Refuse it before opening the slot, even if a caller skipped the menu rules.
    if (!Gta2kWorldEnabled()) {
        for (auto thread = CTheScripts::pActiveScripts; thread; thread = thread->GetNext())
            if (thread->m_nIp >= SIZE_MAIN_SCRIPT) return false;
    }
    _psGetUserFilesFolder();
    // Keep direct creation for empty slots. An existing slot must survive
    // even if the serializer fails after writing part of the new game.
    const DWORD attributes = GetFileAttributesA(ValidSaveName);
    const bool overwrite = attributes != INVALID_FILE_ATTRIBUTES;
    char pending[MAX_PATH];
    const char *output = ValidSaveName;
    if (overwrite) {
        if (attributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
            return false;
        // Stay in the same directory and keep the path within MAX_PATH.
        const int prefix = int(strlen(ValidSaveName) - strlen("GTA3sf1.b"));
        const DWORD token = GetTickCount() ^ (GetCurrentProcessId() * 2654435761u);
        const int n = snprintf(pending, sizeof(pending), "%.*s%08lx.tmp", prefix, ValidSaveName, token);
        if (n < 0 || size_t(n) >= sizeof(pending)) return false;
        output = pending;
    } else if (GetLastError() != ERROR_FILE_NOT_FOUND) {
        return false;
    }
    // Exclusive create also protects a slot that appeared after the check.
    int file = CFileMgr::OpenFile(output, "wbx");
    if (!file) return false;
    nErrorCode = SAVESTATUS_SUCCESSFUL;
#ifdef MISSION_REPLAY
    if (!IsQuickSave)
#endif
        DoGameSpecificStuffBeforeSave();
    outputRecord = 0;
    const bool written = GenericSave(file);
    const bool closed = CFileMgr::CloseFile(file) == 0;
    if (!closed || !written || nErrorCode != SAVESTATUS_SUCCESSFUL ||
        (overwrite && !MoveFileExA(pending, ValidSaveName, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))) {
        nErrorCode = closed ? SAVESTATUS_ERR_SAVE_WRITE : SAVESTATUS_ERR_SAVE_CLOSE;
        DeleteFileA(output);
        return false;
    }
    Re3DarkelSaveProgress(ValidSaveName);
    return true;
}

bool C_PcSave::PcClassSaveRoutine(int32 file, uint8 *data, uint32 size)
{
    const uint32 aligned = align4bytes(size);
    if (size > sizeof(work_buff) || !CollectionRecord(outputRecord++, data, size, Gta2kWorldEnabled()) ||
        CFileMgr::Write(file, (const char*)&size, sizeof(size)) != sizeof(size) ||
        CFileMgr::Write(file, (const char*)data, aligned) != aligned ||
        CFileMgr::GetErrorReadWrite(file)) {
        nErrorCode = SAVESTATUS_ERR_SAVE_WRITE;
        strcpy(SaveFileNameJustSaved, ValidSaveName);
        return false;
    }
    for (unsigned i = 0; i < sizeof(size); ++i) CheckSum += ((uint8*)&size)[i];
    for (uint32 i = 0; i < aligned; ++i) CheckSum += data[i];
    return true;
}
