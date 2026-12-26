// Compile the production SaveSlot against a small serializer. File creation,
// close, sharing, permissions and replacement use the real Windows filesystem.
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>

using int32 = int;
enum { SAVESTATUS_SUCCESSFUL, SAVESTATUS_ERR_SAVE_CREATE,
       SAVESTATUS_ERR_SAVE_WRITE, SAVESTATUS_ERR_SAVE_CLOSE };
struct C_PcSave {
    int nErrorCode;
    bool SaveSlot(int32);
};
struct Thread { int m_nIp; Thread *GetNext() { return nullptr; } };
namespace CTheScripts { Thread *pActiveScripts; }
constexpr int SIZE_MAIN_SCRIPT = 128 * 1024;
static char ValidSaveName[] = "test saves\\GTA3sf1.b";
static void MakeValidSaveName(int) {}
static bool Gta2kWorldEnabled() { return false; }
static void _psGetUserFilesFolder() {}
static void DoGameSpecificStuffBeforeSave() {}
static int progress;
static void Re3DarkelSaveProgress(const char *path) {
    if (!strcmp(path, ValidSaveName)) ++progress;
}

static std::string mode, opened;
static FILE *stream;
namespace CFileMgr {
    int OpenFile(const char *path, const char *flags) {
        opened = path;
        stream = fopen(path, flags);
        return stream ? 1 : 0;
    }
    int CloseFile(int) {
        const int result = fclose(stream);
        return mode == "close" ? EOF : result;
    }
}
static bool GenericSave(int) {
    const bool partial = mode == "short" || mode == "interrupt";
    const size_t count = fwrite("complete", 1, partial ? 3 : 8, stream);
    if (mode == "interrupt" && count == 3 && !fflush(stream)) ExitProcess(42);
    return count == 8;
}
#include "SaveSlot.inc"

int main(int argc, char **argv) {
    if (argc != 2) return 1;
    mode = argv[1];
    HANDLE lock = INVALID_HANDLE_VALUE;
    if (mode == "locked") {
        lock = CreateFileA(ValidSaveName, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (lock == INVALID_HANDLE_VALUE) return 2;
    }
    if (mode == "readonly" && !SetFileAttributesA(ValidSaveName, FILE_ATTRIBUTE_READONLY)) return 3;
    C_PcSave pc{};
    const bool saved = pc.SaveSlot(0);
    if (lock != INVALID_HANDLE_VALUE) CloseHandle(lock);
    if (mode == "readonly" && !SetFileAttributesA(ValidSaveName, FILE_ATTRIBUTE_NORMAL)) return 4;
    const bool expected = mode == "fresh" || mode == "overwrite";
    if (saved != expected || (pc.nErrorCode == SAVESTATUS_SUCCESSFUL) != expected) return 5;
    if (progress != int(expected)) return 6;
    if (mode == "fresh" && opened != ValidSaveName) return 7;
    return 0;
}
