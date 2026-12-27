// Called only by the hidden verification controller in a disposable extraction.
#include "GenericGameStorage.h"
#include "Stats.h"

static int VerifySlotNumber()
{
    const char* v = std::getenv("RNC_SLOT_TEST");
    if (!v || v[0] < '1' || v[0] > '3' || v[1]) return 0;
    char path[MAX_PATH]{};
    DWORD len = GetModuleFileNameA(nullptr, path, MAX_PATH);
    if (!len || len >= MAX_PATH) return 0;
    char* slash = strrchr(path, '\\');
    if (!slash || strcpy_s(slash+1, MAX_PATH-(slash+1-path), "slot-test.enabled") ||
        GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return 0;
    return v[0] - '0';
}

static void SlotEvidence(const char* phase)
{
    FILE* f = fopen("slot-test.txt", "a");
    if (!f) return;
    fprintf(f, "%s pid=%lu passed=%d last=%.3s cash=%d mission=%d error=%d path=%s\n",
        phase, GetCurrentProcessId(), int(CStats::MissionsPassed), CStats::LastMissionPassedName,
        int(CWorld::Players[CWorld::PlayerInFocus].m_nMoney), int(CTheScripts::IsPlayerOnAMission()),
        int(PcSaveHelper.nErrorCode), DefaultPCSaveFileName);
    for (auto s=CTheScripts::pActiveScripts; s; s=s->next)
        if (s->m_nIp >= SIZE_MAIN_SCRIPT)
            fprintf(f, "stream %.8s ip=%u\n", s->m_abScriptName, unsigned(s->m_nIp-SIZE_MAIN_SCRIPT));
    fclose(f);
}

// Use the running game's SCM success handlers. Skip the objectives, never
// patch the script or assign progress counters. Reject other layouts.
static bool VerifyFinishLuigi(int point)
{
    const int base[] = {191371,208095,212181};
    const int entry[] = {206808,211601,217881};
    const int key[] = {206819,211610,217890};
    const int i = point - 1;
    if (CTheScripts::NumberOfMissionScripts != 80 ||
        CTheScripts::MultiScriptArray[19+i] != base[i]) return false;
    auto data = CTheScripts::ScriptSpace + SIZE_MAIN_SCRIPT;
    CRunningScript* thread = nullptr;
    for (auto s=CTheScripts::pActiveScripts; s; s=s->next)
        if (s->m_nIp >= SIZE_MAIN_SCRIPT) thread = s;
    if (i == 0) {
        if (!thread || !thread->m_bIsMissionScript || memcmp(data+2,"EIGHT",5)) return false;
    } else {
        if (thread || CTheScripts::IsPlayerOnAMission()) return false;
        int length = CTheScripts::MultiScriptArray[20+i] - base[i];
        if (length <= key[i]+3-base[i] || length > SIZE_MISSION_SCRIPT) return false;
        FILE* file = fopen("data/main.scm","rb");
        if (!file) return false;
        bool read = fseek(file, base[i], SEEK_SET)==0 && fread(data,1,length,file)==size_t(length);
        fclose(file);
        if (!read) return false;
    }
    const char* expected[] = {"LM1","LM2","LM3"};
    if (memcmp(data+key[i]-base[i],expected[i],3) || data[44]!=0x4e ||
        data[key[i]-base[i]-2]!=0x18 || data[key[i]-base[i]-1]!=3) return false;
    if (!thread) {
        thread = CTheScripts::StartNewScript(SIZE_MAIN_SCRIPT);
        if (!thread) return false;
        thread->m_bIsMissionScript = thread->m_bMissionFlag = true;
        CTheScripts::bAlreadyRunningAMissionScript = true;
    }
    thread->m_nStackPointer = 1;
    thread->m_anStack[0] = SIZE_MAIN_SCRIPT + (i ? 44 : 37);
    thread->m_nWakeTime = 0;
    thread->m_nIp = SIZE_MAIN_SCRIPT + entry[i] - base[i];
    return true;
}

static void VerifySlotFrame(int slot)
{
    static unsigned frames;
    static int point;
    ++frames;
    const bool load = CollectionFeatures::Enabled("RNC_SLOT_LOAD");
    if (frames == 1) SlotEvidence("ready");
    if (frames < 40) return;
    if (!load && point < slot && frames >= unsigned(40 + point * 90)) {
        SlotEvidence("before");
        MakeValidSaveName(slot-1);
        if (!ValidSaveName[0] || GetFileAttributesA(ValidSaveName) != INVALID_FILE_ATTRIBUTES ||
            (point == 0 && PcSaveHelper.SaveSlot(slot-1))) {
            SlotEvidence("unexpected-write");
            RsGlobal.quit = true;
            return;
        }
        if (!VerifyFinishLuigi(++point)) {
            SlotEvidence("unsupported");
            RsGlobal.quit = true;
        }
        return;
    }
    if (frames < unsigned(load ? 100 : 40 + slot*90)) return;
    if (!load) {
        MakeValidSaveName(slot-1);
        if (!ValidSaveName[0] || GetFileAttributesA(ValidSaveName) != INVALID_FILE_ATTRIBUTES ||
            CTheScripts::IsPlayerOnAMission() || !PcSaveHelper.SaveSlot(slot-1)) {
            SlotEvidence("save-failed");
            RsGlobal.quit = true;
            return;
        }
    }
    SlotEvidence(load ? "loaded" : "saved");
    betaComplete = BetaCapture(load ? "slot-loaded.ppm" : "slot-saved.ppm");
    RsGlobal.quit = true;
}
