"""Use the local PC script to exercise the exact compiled mission adapter.

Set GTA_COLLECTION_ORIGINAL to the classic game folder. No mission bytecode
or player assets are included in this test.
"""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

from tools.scm_gta3 import header


ROOT = Path(__file__).resolve().parents[1]

PROBE = r"""
#include "ModData.h"
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <initializer_list>
#include <io.h>
#define assert(condition) do { if (!(condition)) return __LINE__; } while (0)
using uint32 = unsigned; using int32 = int; using wchar = wchar_t;
enum { SIZE_MAIN_SCRIPT=131072, SIZE_MISSION_SCRIPT=32768, MAX_NUM_MISSION_SCRIPTS=80, MI_SPECIAL02=27, BLIP_CHAR, BLIP_DISPLAY_BOTH,
       RADAR_TRACE_GREEN, RADAR_TRACE_RED, MUSICMODE_CUTSCENE, STREAMED_SOUND_GAME_COMPLETED };
struct CRunningScript {
    bool m_bIsMissionScript=true, m_bMissionFlag=true;
    char m_abScriptName[8]="cat1";
    uint32 m_nIp;
    void SetIP(uint32 value) { m_nIp=value; }
};
namespace CTheScripts {
    unsigned char ScriptSpace[SIZE_MAIN_SCRIPT+9374];
    int MultiScriptArray[80], NumberOfMissionScripts=80, globals[17252/4];
    int GetSizeOfVariableSpace() { return 17252; }
    int* GetPointerToScriptVariable(int offset) { return &globals[offset/4]; }
}
namespace CStreaming { bool loaded=true; bool HasModelLoaded(int) { return loaded; } }
struct Camera { bool m_FadeTargetIsSplashScreen = true; } TheCamera;
namespace BetaDamScene {
    bool enabled=true, ready=false;
    int ticks;
    bool Enabled() { return enabled; }
    struct Cast { int rival; };
    Cast Plan() { return {MI_SPECIAL02}; }
    bool Tick(int) { ++ticks; return ready; }
    void Reset() { ready=false; }
}
struct CPed {
    CPed* m_leader=nullptr;
    bool dead=false;
    bool DyingOrDead() { return dead; }
} player, maria, guard;
CPed* FindPlayerPed() { return &player; }
namespace CPools {
    struct Pool {
        int GetSize() { return 3; }
        CPed* GetAt(int h) { return h==256 ? &maria : h==512 ? &guard : nullptr; }
    } pool;
    Pool* GetPedPool() { return &pool; }
}
void AsciiToUnicode(const char*, wchar*) {}
namespace CMessages { void AddMessageJumpQ(wchar*,int,int) {} void ClearThisPrint(wchar*) {} }
namespace CRadar {
    int target=-1;
    void ClearBlip(int) { target=-1; }
    int SetEntityBlip(int,int h,int,int) { target=h; return 3; }
    void ChangeBlipScale(int,int) {}
}
struct Music {
    int track=STREAMED_SOUND_GAME_COMPLETED;
    int GetMusicMode() { return MUSICMODE_CUTSCENE; }
    int GetNextTrack() { return track; }
} MusicManager;
struct Samples {
    int pos=0;
    int GetStreamedFilePosition() { return pos; }
    void StartStreamedFile(int,int t) { pos=t; }
} SampleManager;
#include "BetaDamMission.inc"
int main() {
    using namespace CTheScripts;
    _setmode(_fileno(stdin), _O_BINARY);
    auto* code=ScriptSpace+SIZE_MAIN_SCRIPT;
    assert(fread(code,1,9374,stdin)==9374);
    MultiScriptArray[79]=597179;
    CRunningScript cat;
    auto run=[&](uint32 offset) {
        cat.m_nIp=SIZE_MAIN_SCRIPT+offset;
        if (BetaDamMission::Step(cat)) return -1;
        return int(cat.m_nIp-SIZE_MAIN_SCRIPT);
    };
    BetaDamScene::enabled=false; assert(run(4220)==4220);
    BetaDamScene::enabled=true;
    cat.m_bMissionFlag=false; assert(run(4220)==4220);
    cat.m_bMissionFlag=true;
    code[4326]^=1; assert(run(4220)==4220); code[4326]^=1;
    CStreaming::loaded=false; assert(run(4220)==4220); CStreaming::loaded=true;
    assert(run(2340)==2347 && run(2681)==2688 && run(2785)==2792 && run(3550)==3557);
    assert(run(4220)==4253 && run(4313)==4326);
    globals[552/4]=256; globals[17208/4]=10000;
    assert(run(4707)==4707 && CRadar::target==256);
    maria.m_leader=&player;
    for (int slot : {17088,17092,17132,17136,17152}) {
        globals[slot/4]=512;
        assert(run(4707)==4707 && CRadar::target==512);
        globals[slot/4]=-1;
    }
    maria.dead=true; assert(run(4707)==4707); maria.dead=false;
    player.dead=true; assert(run(4707)==4707); player.dead=false;
    globals[17208/4]=0; assert(run(4707)==4707);
    assert(run(6780)==6780 && CRadar::target==-1 && run(5444)==5444);
    globals[17208/4]=1000;
    assert(run(4220)==4253 && run(4707)==4737 && run(4742)==5272);
    assert(run(5396)==5396 && !TheCamera.m_FadeTargetIsSplashScreen);
    assert(run(5444)==-1 && run(5444)==-1);
    BetaDamScene::ready=true;
    assert(run(5444)==5444 && BetaDamScene::ticks==3);
    assert(run(6088)==6088);
    globals[596/4]=31500; SampleManager.pos=31750;
    assert(run(6088)==6088);
    SampleManager.pos=32000;
    assert(run(6088)==6695 && SampleManager.pos==66666);
    assert(run(6738)==6762 && run(6766)==6766 && run(6818)==6818);
    assert(run(6867)==6867 && run(4313)==4313);
    assert(run(4220)==4253);
    MusicManager.track=-1; SampleManager.pos=0;
    assert(run(6123)==6695 && SampleManager.pos==0);
    BetaDamMission::Reset();
    assert(run(5444)==5444);
}
"""


class DamMissionTest(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt" and os.getenv("GTA_COLLECTION_ORIGINAL"),
                         "requires Windows and the user's PC script")
    def test_native_mission_gate(self):
        data = (Path(os.environ["GTA_COLLECTION_ORIGINAL"]) / "data/main.scm").read_bytes()
        start = header(data)["offsets"][-1]
        self.assertEqual((start, len(data) - start), (597179, 9374))
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        flags = subprocess.CREATE_NO_WINDOW
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=flags).strip()
        with TemporaryDirectory() as work:
            for name in ("Font.h", "MusicManager.h", "Radar.h", "sampman.h"):
                (Path(work) / name).touch()
            (Path(work) / "probe.cpp").write_text(PROBE, encoding="utf-8")
            command = (f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /I. '
                       f'/I"{ROOT / "src/engine/integration"}" probe.cpp')
            result = subprocess.run(command, cwd=work, shell=True, capture_output=True, creationflags=flags)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            subprocess.run([Path(work) / "probe.exe"], input=data[start:], cwd=work,
                           env=dict(os.environ, GTA_COLLECTION_TABLE_missions=str(ROOT / "mods/open_beta/data/missions.tsv")),
                           check=True, timeout=15, creationflags=flags)
