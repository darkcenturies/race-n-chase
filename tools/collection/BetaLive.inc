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
    return id=="beta-door-cover" || id=="beta-blast-light" || id=="beta-impact-blood" || id=="beta-detached-heads" ||
           id=="beta-manana-horn" || id=="beta-shot-kick" || id=="beta-player-walk" || id=="e3-colour-filter" || id=="e3-light-glows" ||
           id=="e3-lit-tiles" || id=="beta-no-light-streaks" || id=="beta-headlight-flares";
}
// A model hook can change its output while all file hashes stay the same.
// Include these slots in the normal stream refresh even on a priority tie.
static const char* modelTarget(const std::string& id) {
    if(id=="beta-bagels")return "coffee";
    if(id=="beta-donkey-magazine")return "donkeymag";
    if(id=="beta-gold-bullion")return "bullion";
    if(id=="beta-space-paint")return "blista";
    if(id=="beta-yakuza-trim")return "yakuza";
    if(id=="beta-lc-plates" || id=="pack-beta-finish" || id=="beta-dark-glass" ||
       id=="beta-vehicle-lighting" || id=="beta-gta3d-reflections" ||
       id=="loose-vehicle-571f18525be589544f1a")return "*";
    return nullptr;
}
static bool modelChange(const std::string& id) { return modelTarget(id)!=nullptr; }
static bool modelChangeMatches(const std::string& id,bool enabled) {
    using namespace CollectionFeatures;
    if(id=="pack-beta-finish")
        return (Component("loose-vehicle-571f18525be589544f1a",false) || Component("beta-dark-glass",false) ||
                Component("beta-vehicle-lighting",false) || Component("beta-gta3d-reflections",false))==enabled;
    return Component(id.c_str(),false)==enabled;
}
static bool supported(const std::string& id) {
    return betaComposer && !BetaSimpleSwitch(id) &&
           !(id=="pack-beta-loading" && CollectionFeatures::BetaStory());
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
    const bool hookOnly=modelChange(id) && id!="pack-beta-finish" &&
        id!="loose-vehicle-571f18525be589544f1a" && id!="beta-gta3d-reflections" &&
        (!Enabled("GTA_COLLECTION_CLASSIC") || BetaStream::generation);
    if(visual(id) || id=="e3-ambient-occlusion" || hookOnly){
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
        InvalidateProfile();
        if(id=="e3-ambient-occlusion")BetaAmbientOcclusion()=enabled;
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
        "GTA_COLLECTION_BETA_VEGETATION","GTA_COLLECTION_III_BETA"}){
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
        if(!sync("txd/loadsc0.txd","collection-live/beta-options/loadsc0.txd"))return false;
        betaLoadingOverride=true;
        BetaPause()=Component("e3-startup",false);
        BetaLoading()=Component("e3-loading",false);
        BetaLogo()=Component("e3-logo",false);
        LongerLoadingScreens()=Component("e3-loading-hold",false);
        return true;
    };
    auto refreshHud=[&]() {
        const char* target="collection-live/beta-options/models/hud.txd";
        return sync("models/hud.txd",target) && CollectionReloadHud(target,false);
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
            ok=refreshHud();
        }
    }else if(id=="pack-beta-loading"){
        ok=refreshLoading() && (BetaLoading()||BetaLogo()||BetaPause()||LongerLoadingScreens())==enabled;
    }else if(id=="e3-weather"){
        ok=refreshTimecycle();
    }else if(id=="pack-beta-world"){
        ok=refreshWorld();
    }else{
        // Ungrouped Classic entries and loose folders can affect several readers.
        // The composer supplies the full winning layers, including on removal.
        std::set<std::string> readers;
        std::ifstream hints(root/"collection-readers.txt");
        std::string reader;
        while(hints>>reader)readers.insert(reader);
        const bool radar=id=="pack-beta-radar" || readers.count("radar");
        const bool vehicle=id=="pack-beta-vehicles" || readers.count("vehicles");
        const bool city=id=="pack-beta-city" || readers.count("city");
        if(vehicle)VehicleAntennas()=Component("rc-vehicle-antennas",false);
        if(id=="pack-beta-cast" || readers.count("cast")){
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
            BetaWeaponHud()=Component("e3-weapon-icons",false);
            BetaPager()=Component("beta-pager",false);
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
        if(readers.count("audio") && !BetaLiveAudio("pack-beta-audio",enabled,path))return false;
        if(readers.count("sounds") && !BetaLiveAudio("pack-beta-sounds",enabled,path))return false;
        if(((city && BetaStory()) || readers.count("script")) &&
           !BetaLiveScript(path,"pack-beta-story-cars",enabled))return false;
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
