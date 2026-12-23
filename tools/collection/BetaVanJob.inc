// The PC ice cream job is already in both supported Story scripts. Let the
// native interpreter handle the part between entering the van and the result.
// Never start the Diablo phone thread or run its cash / progress epilogue.
#include "FileMgr.h"
namespace {
namespace VanJob {
constexpr uint32 offset = 361198;
constexpr uint32 entry = 362197 - offset;
constexpr uint32 failed = 364616 - offset;
constexpr uint32 passed = 364633 - offset;
using Block = std::array<uint8,364758 - offset>;
static_assert(sizeof(Block) <= SIZE_MISSION_SCRIPT, "mission block too large");
Block program;
CRunningScript thread;
bool active;
constexpr int first = 9532;
struct Variables {
    int32 mode, area, locals[(9632-first)/4];
    void exchange() {
        std::swap(mode, *CTheScripts::GetPointerToScriptVariable(48));
        std::swap(area, *CTheScripts::GetPointerToScriptVariable(40));
        for (size_t i=0; i<std::size(locals); ++i)
            std::swap(locals[i], *CTheScripts::GetPointerToScriptVariable(first + int(i)*4));
    }
    int32& at(int key) { return locals[(key-first)/4]; }
} vars;

// Mirror the host's mission-flow scratch lease. Restore even on early return,
// including the two shared scratch globals and all phone-job handle slots.
struct Scope {
    Block saved;
    Scope() {
        auto slot = CTheScripts::ScriptSpace + SIZE_MAIN_SCRIPT;
        std::memcpy(saved.data(), slot, saved.size());
        std::memcpy(slot, program.data(), program.size());
        vars.exchange();
    }
    ~Scope() {
        vars.exchange();
        std::memcpy(CTheScripts::ScriptSpace + SIZE_MAIN_SCRIPT, saved.data(), saved.size());
    }
};

bool load() {
    if(CTheScripts::MultiScriptArray[41]!=offset ||
       CTheScripts::MultiScriptArray[42]!=offset+program.size() ||
       CTheScripts::GetSizeOfVariableSpace()<9632) return false;
    const auto path = std::string(CFileMgr::GetRootDirName())+"data\\main.scm";
    auto file=std::fopen(path.c_str(),"rb");
    if(!file) return false;
    const bool ok=std::fseek(file,offset,SEEK_SET)==0 &&
        std::fread(program.data(),1,program.size(),file)==program.size();
    std::fclose(file);
    if(!ok) return false;
    uint32 crc=~0u;
    for(uint8 byte : program) {
        crc^=byte;
        for(int bit=0;bit<8;++bit) crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    return ~crc==0xd1d44fa4u;
}
}
}

bool BetaVanBegin() {
    using namespace VanJob;
    if(active || CTheScripts::bAlreadyRunningAMissionScript || !load()) return false;
    if(!LoadModel(nullptr,10)) return false;
    // STORE_CAR_PLAYER_IS_IN uses the campaign's shared StoreVehicleIndex
    // outside a mission thread. Bind our own van without changing that slot.
    auto* van=FindPlayerVehicle();
    if(!van || van->GetModelIndex()!=MI_MRWHOOP) return false;
    vars={};
    vars.at(9568)=CPools::GetVehiclePool()->GetIndex(van);
    for(int key : {9536,9544,9572,9576,9580,9584}) vars.at(key)=-1;
    thread.Init();
    thread.SetIP(SIZE_MAIN_SCRIPT+entry);
    active=true;
    return true;
}

int BetaVanTick(uint32 now) {
    using namespace VanJob;
    if(!active || CTheScripts::bAlreadyRunningAMissionScript) return -1;
    if(thread.m_nWakeTime && int32(now-thread.m_nWakeTime)<0) return 0;
    Scope scope;
    for(int n=0; n<256; ++n){
        const uint32 ip=thread.m_nIp-SIZE_MAIN_SCRIPT;
        if(ip==passed) return 1;
        if(ip<entry || ip>=failed) return -1;
        if(ip==362672-offset && (!LoadModel(nullptr,10) || Free(CPools::GetPedPool())<10)) return -1;
        if(thread.ProcessOneCommand()) return 0;
    }
    return -1;
}

void BetaVanEnd() {
    using namespace VanJob;
    if(!active) return;
    active=false;
    for(int key : {9536,9544}) ClearBlip(nullptr,vars.at(key));
    for(int key : {9572,9576,9580,9584}){
        if(vars.at(key)<0 || !CPools::GetPedPool()) continue;
        auto p=CPools::GetPedPool()->GetAt(vars.at(key));
        if(p) CTheScripts::CleanUpThisPed(p);
    }
}
