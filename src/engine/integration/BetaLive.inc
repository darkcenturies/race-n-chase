// Called only by the CLR-hosted III profiles. Native consumers stay on the
// game thread; the composer must finish before any live resource is released.
#include "AnimManager.h"
#include "Pools.h"
#include "Building.h"
#include "Collision.h"
#include "CollisionRecord.h"
#include "FileLoader.h"
#include "FileMgr.h"
#include "Radar.h"
#include "Streaming.h"
#include "WaterLevel.h"
#include "ZoneCull.h"
#include <set>
#include <stdexcept>
extern bool BetaVerifyClaude();
extern unsigned CollectionBetaAoFrames();
extern unsigned BetaColourFilterFrames();
extern bool BetaApplyVisual(const char*,bool);
extern bool BetaVisualMatches(const char*,bool);
extern bool BetaLiveCapture(const char*);
extern bool BetaLiveAudioMatches(const std::string&,bool);
extern bool BetaLiveAnimationMatches(bool);
extern bool BetaLivePlacement(const char*);
static bool betaTimeOverride;
bool BetaUsingTimecycle(){return betaTimeOverride;}
static bool betaWorldOverride, betaWorldTimeRead, betaWorldWaterRead;
bool BetaUsingWorld() { return betaWorldOverride; }
void BetaWorldTimeRead(bool read) { betaWorldTimeRead=read; }
void BetaWorldWaterRead(bool read) { betaWorldWaterRead=read; }
static bool betaLoadingOverride,betaHudOverride;
bool BetaUsingLoading() { return betaLoadingOverride; }
extern int BetaMapEdits();
extern void BetaStaticSlots(std::set<int>&);
extern void BetaLivePlacementFinish();
extern bool BetaLiveScript(const char*,const char*,bool);
extern bool BetaLiveScriptPending();
extern bool BetaLiveScriptReady();
namespace {
bool ReloadParticleDictionary(const std::filesystem::path&);
bool ReloadBetaMenu(bool);
const char* BetaMenuVariant(bool);
}
#include "BetaLiveStreams.inc"
using LivePrepare=int (WINAPI*)(const char*,char*,int);
static LivePrepare betaComposer;
extern "C" __declspec(dllexport) void WINAPI CollectionRegisterLive(LivePrepare prepare) {
    betaComposer=prepare;
}
namespace BetaLive {
namespace fs=std::filesystem;
static unsigned transactions;
static std::string observed;
static bool visual(const std::string& id) {
    for (const auto& r : ModData::Rows("groups"))
        if (r.size()==2 && r[0]=="visual" && id==r[1]) return true;
    return false;
}
static const char* modelTarget(const std::string& id, bool hooksOnly=false) {
    for (const auto& r : ModData::Rows("groups"))
        if (r.size()==4 && r[0]=="model" && id==r[1] && (!hooksOnly || r[3]=="hook"))
            return r[2].c_str();
    return nullptr;
}
static bool modelChange(const std::string& id) { return modelTarget(id)!=nullptr; }
static bool modelChangeMatches(const std::string& id,bool enabled) {
    using namespace CollectionFeatures;
    if(id==ModData::MenuOwner("finish")) {
        for(const auto& r:ModData::Rows("groups")) {
            if(r.size()!=5 || r[0]!="linked" || r[2]!=id)continue;
            std::istringstream members(r[4]);
            std::string key;
            while(members>>key) {
                if(key=="@paint")
                    for(const auto& row:ModData::Rows("resources"))
                        if(row.size()==2 && row[0]=="paint-provider"){key=row[1];break;}
                if(Component(key.c_str(),false))return enabled;
            }
            return !enabled;
        }
        return false;
    }
    return Component(id.c_str(),false)==enabled;
}
static bool supported(const std::string& id) {
    return betaComposer && !BetaSimpleSwitch(id) &&
           !(id==ModData::MenuOwner("loading") && CollectionFeatures::SessionPolicy("StoryLoading"));
}
#ifdef RNC_QA
// Verification of the complete shipped preset. Custom partial selections can
// still use the ordinary switch without these full-preset expectations.
static bool cityMatches(bool enabled) {
    using namespace CollectionFeatures;
    if(!betaWorldTimeRead || !BetaStream::edits || !BetaStream::placements ||
       !BetaStream::collisions || !BetaStream::casinoCollision ||
       (SessionPolicy("LiveMissionScript") && !BetaLiveScriptReady()))return false;
    bool observed=false;
    for(const auto& row:ModData::Rows("groups")){
        if(row.size()<2)continue;
        if(row[0]=="probe-component" && Component(row[1].c_str(),false)!=enabled)return false;
        if(row[0]=="probe-file" && bool(BetaStream::current.count(row[1]))!=enabled)return false;
        if(row[0]!="probe-model")continue;
        int effects;float distance;
        if(row.size()!=6 || !ModData::Integer(row[enabled?2:3],effects) ||
           !ModData::Number(row[enabled?4:5],distance))return false;
        auto* model=CModelInfo::GetModelInfo(row[1].c_str(),nullptr);
        if(!model || model->GetNum2dEffects()!=effects)return false;
        if(distance>0 && (!model->IsSimple() ||
           static_cast<CSimpleModelInfo*>(model)->m_lodDistances[0]!=distance))return false;
        observed=true;
    }
    return observed;
}
#endif
static bool isScript(const std::string& id) {
    for(const auto& r:ModData::Rows("scripts"))
        if(r.size()==3 && r[0]=="live" && r[1]==id && r[2]!="text")return true;
    return false;
}
static bool apply(const std::string& id,bool enabled) try {
    using namespace CollectionFeatures;
    observed.clear();
    BetaStream::edits=BetaStream::collisions=BetaStream::placements=0;
    const bool hookOnly=modelTarget(id,true) &&
        (!Enabled("GTA_COLLECTION_CLASSIC") || BetaStream::generation);
    if(visual(id) || id==CollectionFeatures::FeatureOwner("BetaAmbientOcclusion") || hookOnly){
        if(id==CollectionFeatures::FeatureOwner("BetaAmbientOcclusion") && enabled &&
           (FrontEndMenuManager.m_nPrefsMSAALevel || !CollectionBetaAoSupported()))return false;
        // These effects have no file overlay. Publish only this key, then
        // change the draw path without rebuilding the map and audio mounts.
        const char* key="GTA_COLLECTION_ACTIVE";
        const char* old=std::getenv(key);
        if(!old)return false;
        const std::string before=old, token="|"+id+"|";
        auto next=before;
        const auto pos=next.find(token);
        if(enabled && pos==std::string::npos)next+=id+"|";
        if(!enabled && pos!=std::string::npos)next.erase(pos,token.size()-1);
        if(_putenv_s(key,next.c_str()))return false;
        InvalidateProfile();
        if(id==CollectionFeatures::FeatureOwner("BetaAmbientOcclusion"))BetaAmbientOcclusion()=enabled;
        else if(hookOnly){
            if(!modelChangeMatches(id,enabled) || !BetaStream::refreshHook(modelTarget(id))){
                _putenv_s(key,before.c_str());
                InvalidateProfile();
                return false;
            }
        }else if(!BetaApplyVisual(id.c_str(),enabled)){
            _putenv_s(key,before.c_str());
            InvalidateProfile();
            BetaApplyVisual(id.c_str(),!enabled);
            return false;
        }
        observed=id;
        ++transactions;
        return true;
    }
    char path[1024]={};
    if (!betaComposer(id.c_str(),path,sizeof(path))) return false;
    const fs::path root(path);
    auto sync=[&](const char* file,const char* dest=nullptr) {
        if(!dest)dest=file;
        const auto src=root/file;
        if(!fs::is_regular_file(src))return false;
        auto data=BetaStream::read(src);
        if(!fs::exists(dest) || data!=BetaStream::read(dest)){
            auto parent=fs::path(dest).parent_path();
            if(!parent.empty())fs::create_directories(parent);
            BetaStream::write(dest,data);
        }
        return true;
    };
    for(const char* key:{"GTA_COLLECTION_ACTIVE","GTA_COLLECTION_VEHICLE_ANTENNAS",
        "GTA_COLLECTION_VEGETATION_ACTIVE","GTA_COLLECTION_DEMO_SESSION"}){
        char value[32768]={};
        auto n=GetEnvironmentVariableA(key,value,sizeof(value));
        if(n>=sizeof(value) || _putenv_s(key,value))return false;
        InvalidateProfile();
    }
    bool playing=!FrontEndMenuManager.m_bGameNotLoaded;
    CFileMgr::SetDir("");
    auto refreshTimecycle=[&]() {
        // Always consume the resolved winner. The independent E3 timecycle can
        // override the city lighting, even when the district layer is off.
        if(!sync("data/timecyc.dat","collection-live/beta-options/timecyc.dat"))return false;
        betaWorldTimeRead=false;
        betaTimeOverride=true;
        CTimeCycle::Initialise();
        CTimeCycle::Update();
        return betaWorldTimeRead;
    };
    auto refreshWorld=[&]() {
        // The launch files may be read-locked links to the original data.
        for(auto* file : {"timecyc.dat","particle.cfg","water.dat","waterpro.dat"})
            if(!sync((std::string("data/")+file).c_str(),(std::string("collection-live/beta-options/")+file).c_str()))return false;
        betaWorldTimeRead=betaWorldWaterRead=false;
        betaTimeOverride=betaWorldOverride=true;
        ParticleConfig()="collection-live/beta-options/particle.cfg";
        CTimeCycle::Initialise();
        CTimeCycle::Update();
        if(playing) {
            CParticle::ReloadConfig();
            CWaterLevel::Shutdown();
            CWaterLevel::Initialise("collection-live/beta-options/water.dat");
        }
        return betaWorldTimeRead && (!playing || betaWorldWaterRead);
    };
    auto refreshLoading=[&]() {
        const auto& screen=StoryLoadingSwitch::Screens();
        if(screen.demoFile.empty() || !sync(screen.demoFile.c_str(),screen.live.c_str()))return false;
        betaLoadingOverride=true;
        BetaPause()=Component(FeatureOwner("BetaPause"),false);
        BetaLoading()=Component(FeatureOwner("BetaLoading"),false);
        BetaLogo()=Component(FeatureOwner("BetaLogo"),false);
        LongerLoadingScreens()=Component(FeatureOwner("LongerLoadingScreens"),false);
        return true;
    };
    auto refreshHud=[&]() {
        const char* target="collection-live/beta-options/models/hud.txd";
        return sync("models/hud.txd",target) && CollectionReloadHud(target,false);
    };
    bool ok=false;
    if(id==ModData::MenuOwner("weapons")) {
        if(playing)ok=BetaStream::refreshWeapons(root);
        else {
            BetaStream::pendingWeapons=root;
            ok=true;
        }
    }else if(id==ModData::MenuOwner("audio") || id==ModData::MenuOwner("sounds")) {
        ok=BetaLiveAudio(id,enabled,path);
        if(ok && SessionPolicy("LiveMissionScript") && id==ModData::MenuOwner("audio"))ok=BetaLiveScript(path,id.c_str(),enabled);
    }else if(id==ModData::MenuOwner("animations")){
        ok=BetaLiveAnimation(path,enabled);
    }else if(isScript(id)){
        ok=BetaLiveScript(path,id.c_str(),enabled);
        if(ok && id==ModData::MenuOwner("script-hud")){
            for(auto* mode : {"on","off"}) {
                const auto file=std::string(mode)+"/models/hud.txd";
                if(!sync(("collection-live/"+ModData::MenuOwner("interface")+"/"+file).c_str(),
                         ("collection-live/beta-options/"+file).c_str()))return false;
            }
            betaHudOverride=true;
            ok=refreshHud();
        }
    }else if(id==ModData::MenuOwner("loading")){
        ok=refreshLoading() && (BetaLoading()||BetaLogo()||BetaPause()||LongerLoadingScreens())==enabled;
    }else if(id==ModData::MenuOwner("weather")){
        ok=refreshTimecycle();
    }else if(id==ModData::MenuOwner("world")){
        ok=refreshWorld();
    }else{
        // Ungrouped Classic entries and loose folders can affect several readers.
        // The composer supplies the full winning layers, including on removal.
        std::set<std::string> readers;
        std::ifstream hints(root/"collection-readers.txt");
        std::string reader;
        while(hints>>reader)readers.insert(reader);
        const bool radar=id==ModData::MenuOwner("radar") || readers.count("radar");
        const bool vehicle=id==ModData::MenuOwner("vehicles") || readers.count("vehicles");
        const bool city=id==ModData::MenuOwner("city") || readers.count("city");
        if(vehicle)VehicleAntennas()=Component(ModData::ResourceBinding("antenna").c_str(),false);
        if(id==ModData::MenuOwner("cast") || readers.count("cast")){
            const auto owners=root/"collection-appearance.txt";
            if(!fs::is_regular_file(owners))return false;
            if(fs::file_size(owners)>0 && !sync("collection-appearance.txt"))return false;
        }
        if(modelChange(id) && !modelChangeMatches(id,enabled))return false;
        if(readers.count("handling")){
            const char* target="collection-live/beta-options/handling.cfg";
            if(!sync("data/handling.cfg",target))return false;
            BetaHandlingFile()=target;
            if(playing)mod_HandlingManager.LoadHandlingData();
            if(!BetaHandlingFile())return false;
        }
        if(readers.count("menu") && (!sync("models/menu.txd",BetaMenuVariant(enabled)) ||
           !ReloadBetaMenu(enabled)))return false;
        if(readers.count("particles")){
            const char* target="collection-live/beta-options/particle.txd";
            if(!sync("models/particle.txd",target) || (playing && !ReloadParticleDictionary(target)))return false;
            ParticleDictionary()=target;
        }
        if(readers.count("interface")){
            const char* target="collection-live/beta-options/models/fonts.txd";
            if(!sync("models/fonts.txd",target) || !CollectionReloadFonts(target,false,false,false) ||
               !refreshHud())return false;
            BetaWeaponHud()=Component(FeatureOwner("BetaWeaponHud"),false);
            BetaPager()=Component(FeatureOwner("BetaPager"),false);
        }
        if(readers.count("world")) {
            if(!refreshWorld())return false;
        }else if((city || readers.count("weather")) && !refreshTimecycle())return false;
        if(readers.count("loading") && !refreshLoading())return false;
        if(readers.count("animations") && !BetaLiveAnimation(path,true))return false;
        if(readers.count("weapons")){
            if(playing){if(!BetaStream::refreshWeapons(root))return false;}
            else BetaStream::pendingWeapons=root;
        }
        if(readers.count("audio") && !BetaLiveAudio(ModData::MenuOwner("audio"),enabled,path))return false;
        if(readers.count("sounds") && !BetaLiveAudio(ModData::MenuOwner("sounds"),enabled,path))return false;
        if(((city && SessionPolicy("LiveMissionScript")) || readers.count("script")) &&
           !BetaLiveScript(path,ModData::MenuOwner("script-hud").c_str(),enabled))return false;
        ok=readers.count("direct") || BetaStream::select(root,city,vehicle,radar,modelTarget(id));
    }
    CFileMgr::SetDir("");
    if(ok) { observed=id; ++transactions; }
    return ok;
} catch(const std::exception& ex) {
    std::ofstream("live-errors.txt",std::ios::app)<<id<<" "<<ex.what()<<"\n";
    return false;
}
}
