"""In-process resource refresh for integrated Open Beta profiles."""
from pathlib import Path
import shutil
from .prepare_re3 import replace_once


def patch_cd_stream_sync(text):
    """Keep the Windows channel ABI shared with std.stream and the native reader."""
    sync = text.index("\nCdStreamSync(int32 channel)\n")
    start = text.index("\tif ( _gbCdStreamAsync )", sync)
    end = text.index("\tDWORD NumberOfBytesTransferred;", start)
    old = text[start:end]
    if ("WaitForSingleObject(pChannel->pDoneSemaphore, INFINITE)" not in old
            or "pChannel->bReading = false;" not in old
            or "return pChannel->nStatus;" not in old):
        raise ValueError("Unexpected asynchronous CdStreamSync implementation")
    # Windows x64 only. std.stream clears the sector count, conditionally signals
    # a semaphore, then clears bReading. A token can be missed or left over.
    return text[:start] + r"""    if ( _gbCdStreamAsync )
    {
        volatile CdReadInfo *read = pChannel;
        if (read->nSectorsToRead || read->bReading) {
            read->bLocked = true;
            MemoryBarrier();
            // The token only shortens the wait. The worker owns completion.
            while (read->nSectorsToRead || read->bReading) {
                if (read->nSectorsToRead)
                    WaitForSingleObject(read->pDoneSemaphore, 2);
                else
                    SwitchToThread();
            }
            MemoryBarrier();
            read->bLocked = false;
        }
        return read->nStatus;
    }

""" + text[end:]


def patch(engine: Path):
    root = engine / "src"
    src = Path(__file__).parent
    for name in ("BetaLive.inc", "BetaLiveStreams.inc"):
        shutil.copyfile(src / name, root / "core" / name)
    def edit(path, changes):
        target = root / path
        text = target.read_text(encoding="latin-1")
        for a,b in changes:
            text = replace_once(text,a,b)
        target.write_bytes(text.encode("latin-1"))

    stream = root / "core/CdStream.cpp"
    stream.write_bytes(patch_cd_stream_sync(stream.read_text(encoding="latin-1")).encode("latin-1"))

    # A single-clump replacement read via rwSTREAMFILENAME may reach EOF
    # while probing for the optional pedestrian LOD. Keep the primary clump.
    edit("core/FileLoader.cpp", [
        ("\t\t// Read LOD ped\n\t\tclump = RpClumpStreamRead(stream);\n\t\tInitClump(clump);\n\t\tif(clump){",
         "\t\t// Read LOD ped\n\t\tclump = RpClumpStreamRead(stream);\n\t\tif(clump){\n\t\t\tInitClump(clump);")])
    # Environment keys are updated by the integrated profile composer. Never
    # retain a pointer into the CRT environment across a subsequent _putenv.
    head = root / "core/CollectionFeatures.h"
    text = head.read_text(encoding="latin-1").replace("static const char* active =", "const char* active =")
    for name in ("StoryDarkel", "IiiBeta", "BedfordAvenue","KeepPlayerOutfit",
                 "BetaVehicleLighting","BetaPackPaint","BetaFireTruck"):
        pos = text.index("inline bool "+name+"()")
        text = text[:pos]+text[pos:].replace("static const bool enabled", "const bool enabled",1)
    text = "extern bool BetaSessionDemo(bool);\n"+text
    pos = text.index("inline bool IiiBeta()")
    text = text[:pos]+text[pos:].replace("return enabled;", "return ::BetaSessionDemo(enabled);",1)
    # Mission selection and collection profile are independent. In particular
    # the Demo profile still has its entire mod catalog with the E3 SCM off.
    text = text.replace("(IiiBeta() || BetaStory())", "LinkedBeta()")
    pos = text.index("inline bool IiiBeta()")
    text = text[:pos] + """inline bool LinkedBeta()
{
    static const bool linked = Enabled("GTA_COLLECTION_LINKED_BETA");
    return linked;
}

""" + text[pos:]
    head.write_bytes(text.encode("latin-1"))
    for file in ("modelinfo/CollectionBetaFleet.inc",
                 "vehicles/Automobile.cpp", "extras/BuskerHost.cpp", "renderer/Coronas.cpp",
                 "renderer/Hud.cpp", "renderer/Renderer.cpp", "core/Radar.cpp",
                 "extras/EnvironmentHost.cpp", "extras/HudHost.cpp", "extras/TextHost.cpp"):
        path = root / file
        if path.is_file():
            original = path.read_text(encoding="latin-1")
            updated = original.replace("CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory()",
                                       "CollectionFeatures::LinkedBeta()")
            if updated != original:
                path.write_bytes(updated.encode("latin-1"))
    for file in ("renderer/Coronas.cpp", "renderer/Hud.cpp", "extras/GirlsHost.cpp", "extras/EnvironmentHost.cpp"):
        path = root / file
        lines = path.read_text(encoding="latin-1").splitlines(True)
        for i,s in enumerate(lines):
            if "static const bool " in s and 'CollectionFeatures::Component(' in ''.join(lines[i:i+2]):
                lines[i]=s.replace("static const bool ", "const bool ")
        path.write_bytes(''.join(lines).encode("latin-1"))
    edit("core/Streaming.cpp", [
        ("CStreaming::Update(void)\n{", "CStreaming::Update(void)\n{\n    extern void BetaReleaseUnused();\n    BetaReleaseUnused();")])
    # Resolve reloads in the session, leaving the original linked files alone.
    time = 'ModLoader_TimecycleDat("TIMECYC.DAT", work_buff, sizeof(work_buff), "rb");'
    edit("renderer/Timecycle.cpp", [(time, """extern bool BetaUsingTimecycle();
    extern void BetaWorldTimeRead(bool);
    if(BetaUsingTimecycle()){
        CFileMgr::SetDir("");
        BetaWorldTimeRead(CFileMgr::LoadFile("collection-live/beta-options/timecyc.dat",work_buff,sizeof(work_buff),"rb")>0);
    }else """+time)])
    water = r'ModLoader_WaterproDat("DATA\\waterpro.dat", "rb");'
    edit("renderer/WaterLevel.cpp", [
        ("ms_nNoOfWaterLevels = 0;\n\n#ifdef MASTER", """ms_nNoOfWaterLevels = 0;
    extern bool BetaUsingWorld();
    extern void BetaWorldWaterRead(bool);
    auto openWater = [&](){
        if(!BetaUsingWorld())return """+water+"""
        int file=CFileMgr::OpenFile("collection-live/beta-options/waterpro.dat","rb");
        BetaWorldWaterRead(file>0);
        return file;
    };

#ifdef MASTER"""),
        ('\t\thFile = '+water, '\t\thFile = openWater();'),
        ('\tint32 hFile = '+water, '\tint32 hFile = openWater();')])
    edit("core/main.cpp", [
        ('if(storyPicture && !StoryLoadingSwitch::alternate.empty()){',r"""extern bool BetaUsingLoading();
        if(BetaUsingLoading() && CollectionFeatures::BetaLoading()){
            if(auto* stream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,"../collection-live/beta-options/loadsc0.txd")){
                alternate=CTxdStore::LoadTxd(splashTxdId,stream);
                RwStreamClose(stream,nil);
            }
        }
        if(storyPicture && !StoryLoadingSwitch::alternate.empty()){""")])
    from . import beta_live_audio, beta_live_animation, beta_live_placement, beta_live_script
    for adapter in (beta_live_audio, beta_live_animation, beta_live_placement, beta_live_script):
        adapter.patch(engine)
    if not (root / "core/BetaVerification.inc").is_file():
        return
    edit("core/BetaVerification.inc", [
        ("static unsigned betaPlayFrames;", """bool BetaLiveCapture(const char* path)
{
    return BetaCapture(path);
}
static unsigned betaPlayFrames;"""),
        # Disabling the startup art also turns off the direct-boot flag.
        # Once the verifier reaches gameplay it must still exercise the reverse.
        ("const bool ready = CollectionFeatures::IiiDemo() || menuFrames >= 30 || checkNewGame;",
         "extern bool CollectionLiveStillVerifying();\n    const bool ready = CollectionLiveStillVerifying() || CollectionFeatures::IiiDemo() || menuFrames >= 30 || checkNewGame;"),
        ("        betaStartMs = CTimer::GetTimeInMilliseconds();", """        extern bool CollectionLiveStillVerifying();
        if (CollectionLiveStillVerifying()) { betaPlayFrames=0; return; }
        betaStartMs = CTimer::GetTimeInMilliseconds();""")])
