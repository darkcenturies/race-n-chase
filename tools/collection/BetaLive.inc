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
    return id=="beta-door-cover" || id=="beta-blast-light" || id=="beta-impact-blood" || id=="beta-detached-heads" ||
           id=="beta-manana-horn" || id=="beta-shot-kick" || id=="beta-player-walk" || id=="e3-colour-filter" || id=="e3-light-glows" ||
           id=="e3-lit-tiles" || id=="beta-no-light-streaks" || id=="beta-headlight-flares";
}
// Stream indices, world placements, model creation hooks and compound
// HUD/script edits have no independent live reader. The last two loose
// providers are Cartel Summer D and Petrol Advertising respectively.
static bool requiresRestart(const std::string& id) {
    static const std::set<std::string> ids={
        "pack-beta-cast","pack-beta-city","pack-beta-vehicles","pack-beta-peds",
        "pack-beta-radar","pack-beta-story-cars","pack-beta-finish",
        "beta-bagels","beta-canopy-shadows","beta-donkey-magazine","beta-space-paint",
        "beta-gold-bullion","beta-lc-plates","beta-yakuza-trim",
        "loose-vehicle-019dc8db4a8ed1b45a1b","loose-vehicle-95ef9755d7d56f0b08d4"
    };
    return ids.count(id)!=0;
}
static bool supported(const std::string& id) {
    static const std::set<std::string> ids={
        "pack-beta-animations","iii-beta-demo","pack-beta-loading","beta-paramedic","beta-darkel",
        "pack-beta-audio","pack-beta-sounds","pack-beta-world","beta-alpha-sidearms",
        "e3-weather","e3-ambient-occlusion"
    };
    return betaComposer && (ids.count(id) || visual(id)) && !(id=="pack-beta-loading" && CollectionFeatures::BetaStory());
}
// Verification of the complete shipped preset. Custom partial selections can
// still use the ordinary switch without these full-preset expectations.
static bool cityMatches(bool enabled) {
    using namespace CollectionFeatures;
    if(!betaWorldTimeRead || !BetaStream::edits || !BetaStream::placements ||
       !BetaStream::collisions || !BetaStream::casinoCollision ||
       (BetaStory() && !BetaLiveScriptReady()))return false;
    for(auto* id:{"beta-fulger-portland","beta-portland-finishes","beta-mixed-lighting",
                  "beta-bedford-avenue-e3","beta-campus-courtyard","loose-vehicle-234eb051e35f5d47fbd7"})
        if(Component(id,false)!=enabled)return false;
    for(auto* name:{"casino.dff","casino_garden.dff","lodino.dff","casinogarden.txd",
                    "ctbend.dff","ind_mainten5.dff","road_broadway02.dff"})
        if(bool(BetaStream::current.count(name))!=enabled)return false;
    auto* casino=CModelInfo::GetModelInfo("casino",nullptr);
    auto* garden=CModelInfo::GetModelInfo("casino_garden",nullptr);
    return casino && garden && garden->IsSimple() &&
        static_cast<CSimpleModelInfo*>(garden)->m_lodDistances[0]==(enabled?180.f:100.f) &&
        casino->GetNum2dEffects()==(enabled?25:37) && garden->GetNum2dEffects()==(enabled?0:6);
}
static bool apply(const std::string& id,bool enabled) try {
    using namespace CollectionFeatures;
    observed.clear();
    BetaStream::edits=BetaStream::collisions=BetaStream::placements=0;
    if(visual(id) || id=="e3-ambient-occlusion"){
        if(id=="e3-ambient-occlusion" && enabled &&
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
        if(id=="e3-ambient-occlusion")BetaAmbientOcclusion()=enabled;
        else if(!BetaApplyVisual(id.c_str(),enabled)){
            _putenv_s(key,before.c_str());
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
            fs::create_directories(fs::path(dest).parent_path());
            BetaStream::write(dest,data);
        }
        return true;
    };
    for(const char* key:{"GTA_COLLECTION_ACTIVE","GTA_COLLECTION_VEHICLE_ANTENNAS",
        "GTA_COLLECTION_BETA_VEGETATION","GTA_COLLECTION_III_BETA"}){
        char value[32768]={};
        auto n=GetEnvironmentVariableA(key,value,sizeof(value));
        if(n>=sizeof(value) || _putenv_s(key,value))return false;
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
    bool ok=false;
    if(id=="beta-alpha-sidearms") {
        if(playing)ok=BetaStream::refreshWeapons(root);
        else {
            BetaStream::pendingWeapons=root;
            ok=true;
        }
    }else if(id=="pack-beta-audio" || id=="pack-beta-sounds") {
        ok=BetaLiveAudio(id,enabled,path);
        if(ok && BetaStory() && id=="pack-beta-audio")ok=BetaLiveScript(path,id.c_str(),enabled);
    }else if(id=="pack-beta-animations"){
        ok=BetaLiveAnimation(path,enabled);
    }else if(id=="iii-beta-demo" || id=="beta-paramedic" || id=="beta-darkel" || id=="pack-beta-story-cars"){
        ok=BetaLiveScript(path,id.c_str(),enabled);
        if(ok && id=="pack-beta-story-cars"){
            for(auto* mode : {"on","off"}) {
                const auto file=std::string(mode)+"/models/hud.txd";
                if(!sync(("collection-live/pack-beta-interface/"+file).c_str(),
                         ("collection-live/beta-options/"+file).c_str()))return false;
            }
            betaHudOverride=true;
            if(playing)ok=CollectionReloadHud((root/"models/hud.txd").u8string().c_str(),false);
        }
    }else if(id=="pack-beta-loading"){
        if(!sync("txd/loadsc0.txd","collection-live/beta-options/loadsc0.txd"))return false;
        betaLoadingOverride=true;
        BetaPause()=Component("e3-startup",false);
        BetaLoading()=Component("e3-loading",false);
        BetaLogo()=Component("e3-logo",false);
        LongerLoadingScreens()=Component("e3-loading-hold",false);
        ok=(BetaLoading()||BetaLogo()||BetaPause()||LongerLoadingScreens())==enabled;
    }else if(id=="e3-weather"){
        ok=refreshTimecycle();
    }else if(id=="pack-beta-world"){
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
        ok=betaWorldTimeRead && (!playing || betaWorldWaterRead);
    }else{
        const bool radar=id=="pack-beta-radar";
        const bool vehicle=id=="pack-beta-vehicles";
        const bool city=id=="pack-beta-city";
        if(vehicle)VehicleAntennas()=Enabled("GTA_COLLECTION_VEHICLE_ANTENNAS");
        if(id=="pack-beta-cast" && !sync("collection-appearance.txt"))return false;
        ok=BetaStream::select(root,city,vehicle,radar);
        if(ok && city)ok=refreshTimecycle();
        if(ok && city && BetaStory())
            ok=BetaLiveScript(path,"pack-beta-story-cars",enabled);
    }
    CFileMgr::SetDir("");
    if(ok) { observed=id; ++transactions; }
    return ok;
} catch(const std::exception& ex) {
    std::ofstream("live-errors.txt",std::ios::app)<<id<<" "<<ex.what()<<"\n";
    return false;
}
}
