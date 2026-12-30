#include "ModelServices.h"
#include "SceneryPolicy.h"
#include "SpatialHost.h"
#include "ModHost.h"
#include "Pools.h"
#include "GameDataPath.h"
#include <unordered_map>
#include <unordered_set>
#include <vector>

extern bool CollectionVerifying();
namespace SceneryHost {
using Model=CSimpleModelInfo;
using Setting=bool(*)(const char*,int);
using Generator=RpGeometry*(*)(const ModelServices&,RpGeometry*,bool,int,int*);
static bool enabled,ready;
// The normal visibility pass already binds the campaign for the scan.
// Keep the decision local to this scan, including nested camera passes.
static bool nativeScan;
struct NativeScanScope {
    const bool previous = nativeScan;
    NativeScanScope(){
        nativeScan = Re3View.classic && !Re3View.fullMapLod && !enabled && Re3CampaignProviderAbsent();
    }
    ~NativeScanScope(){ nativeScan = previous; }
};
static Generator generate;
static float longestDetail, longestStreet, longestCoast;

// Keep the existing model handoff and any smaller camera-specific limit.
static float modelBoundary(){
    const float boundary=Gta2kBuildingLodDistance(LOD_DISTANCE);
    // LOD_DISTANCE already includes the camera scale in the stock renderer.
    if(Re3View.classic && !enabled)return boundary;
    return boundary*Max(1.f,TheCamera.LODDistMultiplier);
}

static float sectorDistance(){
    const float previous=modelBoundary();
    if(!ready)return previous;
    const float scale=TheCamera.LODDistMultiplier;
    return SceneryPolicy::sectorReach(previous,Gta2kBuildingLodDistance(LOD_DISTANCE),
        Gta2kBuildingLodDistance(longestDetail)*scale,
        Gta2kBuildingLodDistance(longestStreet)*scale,
        Gta2kBuildingLodDistance(longestCoast)*scale,
        FADE_DISTANCE+STREAM_DISTANCE);
}

struct Mesh {
    RpAtomic* source=nullptr;
    RpAtomic* variant=nullptr;
    void release(){
        if(variant)RpAtomicDestroy(variant);
        variant=nullptr;
        source=nullptr;
    }
};
struct Entry {
    float range=0;
    enum Surface { None, Street, Coast } surface=None;
    int mate=-1;
    int roof=0;
    Mesh detail,far,middle;
    void clear(){ middle.release();detail.release();far.release(); }
};
static std::unordered_map<Model*,Entry> models;
static std::vector<int> buildings;
#ifdef RNC_QA
static int reduced,roofs,drawn;
static bool verify;
#endif

static void reset(){
    for(auto& row:models)row.second.clear();
    models.clear();
    buildings.clear();
#ifdef RNC_QA
    reduced=roofs=0;
#endif

    ready=false;
}

static void prepare(){
    if(ready)return;
    ready=true;
    // Island lists handle big buildings. Dummies still use sectors.
    // Read every authored atomic, including the distant rail and sign
    // meshes. Cache unscaled distances so zoom and the slider remain live.
    longestDetail=longestStreet=longestCoast=0.f;
    for(int id=0;id<MODELINFOSIZE;id++){
        auto* base=CModelInfo::GetModelInfo(id);
        if(!base || !base->IsSimple())continue;
        auto* mi=static_cast<Model*>(base);
        if(mi->m_isBigBuilding && mi->GetObjectID()==-1)continue;
        for(int i=0;i<mi->m_numAtomics && i<3;i++)
            longestDetail=Max(longestDetail,mi->m_lodDistances[i]);
    }
    enabled=ScenerySetting(-1);
#ifdef RNC_QA
    verify=CollectionVerifying();
    if(verify)if(auto* log=fopen("verify-scenery.txt","w")){
        fprintf(log,"enabled=%d\n",int(enabled));
        fclose(log);
    }
#endif

    if(!enabled)return;
    auto range=RncPlugin::resolve<float(*)(const char*,float,float)>("SceneryLODs","Range");
    auto roof=RncPlugin::resolve<int(*)(const char*)>("SceneryLODs","Roof");
    auto useMate=RncPlugin::resolve<bool(*)(const char*)>("SceneryLODs","UseMate");
    generate=RncPlugin::resolve<Generator>("SceneryLODs","Generate");
    if(!generate || !range || !roof){enabled=false;return;}
    std::unordered_set<Model*> linked;
    for(int id=0;id<MODELINFOSIZE;id++){
        auto* m=CModelInfo::GetModelInfo(id);
        if(m && m->IsSimple()){
            auto* mi=static_cast<Model*>(m);
            if(mi->m_isBigBuilding && mi->GetRelatedModel()){
                auto* other=mi->GetRelatedModel();
                linked.insert(other);
                if(useMate && useMate(mi->GetModelName()) && other->m_numAtomics==1 && !other->m_firstDamaged){
                    int slot=-1;
                    if(CModelInfo::GetModelInfo(other->GetModelName(),&slot)==other && slot>=0){
                        models[mi].mate=slot;
                        models[other].range=0;
                    }
                }
            }
        }
    }
    // Independent road tiles are treadables, not slots in the building pool.
    // The terrain's near model can hide the entire shell while one of its
    // streets is still out of range. Keep the actual road across that gap.
    auto roads=CPools::GetTreadablePool();
    for(int i=0;i<roads->GetSize();i++){
        auto* tile=roads->GetSlot(i);
        if(!tile || tile->bIsSubway || tile->m_nodeIndices[PATH_CAR][0]<0)continue;
        auto* m=CModelInfo::GetModelInfo(tile->GetModelIndex());
        if(!m || m->GetModelType()!=MITYPE_SIMPLE)continue;
        auto* mi=static_cast<Model*>(m);
        if(mi->m_isBigBuilding || mi->m_firstDamaged || mi->m_additive || mi->m_isSubway ||
           mi->m_noZwrite || mi->m_drawLast || mi->m_numAtomics!=1 || linked.count(mi) ||
           mi->m_lodDistances[0]<175.f || mi->m_lodDistances[0]>261.f)continue;
        models[mi].surface=!_stricmp(mi->GetModelName(),"ind_land059") ? Entry::Coast : Entry::Street;
    }
    auto pool=CPools::GetBuildingPool();
    for(int i=0;i<pool->GetSize();i++){
        auto* b=pool->GetSlot(i);
        if(!b)continue;
        auto* m=CModelInfo::GetModelInfo(b->GetModelIndex());
        if(!m || !m->IsSimple())continue;
        auto* mi=static_cast<Model*>(m);
        if(mi->m_firstDamaged || mi->m_additive || mi->m_isSubway || mi->m_numAtomics!=1)continue;
        auto* name=mi->GetModelName();
        // These strips also fill the edge of a neighbouring terrain LOD.
        // Their own LOD does not cover that shared edge. Keep both shells
        // on their authored schedules and extend just the supporting detail.
        if(!mi->m_isBigBuilding && linked.count(mi)){
            if(!_stricmp(name,"ind_land055") || !_stricmp(name,"ind_land086") ||
               !_stricmp(name,"ind_land111"))models[mi].surface=Entry::Street;
            if(!_stricmp(name,"ind_land150"))models[mi].surface=Entry::Coast;
        }
        int cap=roof(name);
        float dist=0;
        if(!mi->m_isBigBuilding && !linked.count(mi) && mi->GetColModel() && mi->GetObjectID()==-1)
            dist=range(name,mi->m_lodDistances[0],b->GetBoundRadius());
        if(!cap && !dist)continue;
        auto& e=models[mi];
        e.range=dist;
        e.roof=cap;
        if(dist)buildings.push_back(i);
    }
    for(const auto& item:models){
        if(item.second.surface==Entry::Street)
            longestStreet=Max(longestStreet,item.first->m_lodDistances[0]);
        if(item.second.surface==Entry::Coast)
            longestCoast=Max(longestCoast,item.first->m_lodDistances[0]);
    }
#ifdef RNC_QA
    if(verify)if(auto* log=fopen("verify-scenery.txt","a")){
        fprintf(log,"models=%zu placements=%zu linked=%zu\n",models.size(),buildings.size(),linked.size());
        fclose(log);
    }
#endif


}
static float range(Model* mi){
    if(!enabled)return 0;
    auto row=models.find(mi);
    if(row==models.end())return 0;
    if(row->second.surface!=Entry::None)
        return SceneryPolicy::surfaceRange(mi->GetLargestLodDistance(),
            modelBoundary(),
            row->second.surface==Entry::Coast);
    return row->second.range;
}
static float limit(Model* mi){
    return Max(mi->GetLargestLodDistance(),range(mi));
}
#include "SceneryHandoff.inc"
static RpAtomic* select(Model* mi,float d,CEntity* entity=nullptr){
    auto* a=mi->GetAtomicFromDistance(d);
    if(!enabled)return a;
    auto it=models.find(mi);
    if(it==models.end())return a;
    auto& e=it->second;
    if(e.surface!=Entry::None)return d<range(mi) ? mi->m_atomics[0] : a;
    bool far=!a && d<e.range && d>=mi->GetLargestLodDistance();
    if(far)a=mi->m_atomics[0];
    if(!a || (!far && !e.roof))return a;
    auto& cache=far?e.far:e.detail;
    if(cache.source!=a){
        e.middle.release();
        cache.release();
        cache.source=a;
        int added=0;
        auto* base=RpAtomicGetGeometry(a);
        auto* g=generate(modelServices(),base,far,e.roof,&added);
        if(g){
            cache.variant=RpAtomicCreate();
            if(cache.variant){
                RpAtomicSetGeometry(cache.variant,g,0);
#ifdef RNC_QA
                if(far && g->numTriangles<base->numTriangles)reduced++;
                if(added)roofs++;
                if(verify){
                    if(auto* log=fopen("verify-scenery.txt","a")){
                        fprintf(log,"%s far=%d tris=%d->%d cap=%d\n",mi->GetModelName(),int(far),
                                base->numTriangles,g->numTriangles,added);
                        fclose(log);
                    }
                }
#endif


            }
            g->destroy();
        }
    }
#ifdef RNC_QA
    if(far && ++drawn==1 && verify && reduced==0 && roofs==0){
        static int samples;
        if(samples++<5)if(auto* log=fopen("verify-scenery.txt","a")){
            fprintf(log,"far %s %.1f\n",mi->GetModelName(),d);
            fclose(log);
        }
    }
#endif

    if(far && cache.variant && d>0.f && mi->m_numAtomics==1)
        return handoff(e,e.roof?select(mi,0.f):a,cache.variant,d,mi->GetLargestLodDistance(),e.range,entity);
    return cache.variant?cache.variant:a;
}
static RpAtomic* shell(Model* mi,float d,CEntity* ent){
    if(nativeScan)return mi->GetAtomicFromDistance(d);
    auto* a=select(mi,Gta2kHorizonLodDistance(d,limit(mi)));
    if(!a || !enabled || d>3000.f)return a;
    // A terrain LOD can include several separate streets, even when its
    // pivot exactly matches a single near model. Only replace shells that
    // the provider explicitly approved through UseMate during prepare().
    auto it=models.find(mi);
    if(it==models.end() || it->second.mate<0 || !ent->GetIsOnScreen())return a;
    int id=it->second.mate;
    auto* other=mi->GetRelatedModel();
    if(!other || other!=CModelInfo::GetModelInfo(id))return a;
    if(!CStreaming::ms_disableStreaming && CStreaming::ms_numModelsRequested<12)
        CStreaming::RequestModel(id,0);
    if(!other->m_atomics[0])return a;
    auto row=models.find(other);
    if(row==models.end())return a;
    auto& cache=row->second.far;
    if(!cache.source){
        cache.source=other->m_atomics[0];
        int added=0;
        auto* g=generate(modelServices(),RpAtomicGetGeometry(cache.source),true,row->second.roof,&added);
        if(g){
            cache.variant=RpAtomicCreate();
            if(cache.variant)RpAtomicSetGeometry(cache.variant,g,0);
            g->destroy();
        }
    }
    if(!cache.variant)return cache.source;
    float boundary=Max(mi->GetNearDistance(),other->GetLargestLodDistance());
    return handoff(row->second,select(other,0.f),cache.variant,d,boundary,boundary+160.f,ent);
}
}
bool ScenerySetting(int write){
    using namespace SceneryHost;
    auto read=RncPlugin::resolve<Setting>("SceneryLODs","Setting");
    if(!read)return false;
    if(write>=0)reset();
    return read(Re3ControlIniPath(),write);
}
void SceneryReset(){SceneryHost::reset();}
RpAtomic* SceneryFade(CSimpleModelInfo* mi,float d,float& limit){
    limit=SceneryHost::limit(mi);
    return SceneryHost::select(mi,d);
}
void SceneryEvict(CSimpleModelInfo* mi){
    auto& all=SceneryHost::models;
    auto it=all.find(mi);
    if(it!=all.end())it->second.clear();
}
