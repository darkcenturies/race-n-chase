#include "ModelServices.h"
#include "SceneryPolicy.h"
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
static Generator generate;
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
    int mate=-1;
    int roof=0;
    Mesh detail,far,middle;
    void clear(){ middle.release();detail.release();far.release(); }
};
static std::unordered_map<Model*,Entry> models;
static std::vector<int> buildings;
// A model name alone does not establish that the placements line up.
struct SurfacePair {
    int slot,id;
    bool treadable;
    CEntity* entity() const {
        if(treadable)return CPools::GetTreadablePool()->GetSlot(slot);
        return CPools::GetBuildingPool()->GetSlot(slot);
    }
};
static std::unordered_map<CEntity*,SurfacePair> surfaces;
static bool aligned(CEntity* a,CEntity* b){
    return (a->GetPosition()-b->GetPosition()).MagnitudeSqr()<.0001f &&
           (a->GetRight()-b->GetRight()).MagnitudeSqr()<.000001f &&
           (a->GetForward()-b->GetForward()).MagnitudeSqr()<.000001f &&
           (a->GetUp()-b->GetUp()).MagnitudeSqr()<.000001f;
}
#ifdef RNC_QA
static int reduced,roofs,drawn;
static bool verify;
#endif

static void reset(){
    for(auto& row:models)row.second.clear();
    models.clear();
    buildings.clear();
    surfaces.clear();
#ifdef RNC_QA
    reduced=roofs=0;
#endif

    ready=false;
}

static void prepare(){
    if(ready)return;
    ready=true;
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
    auto pool=CPools::GetBuildingPool();
    std::unordered_multimap<Model*,SurfacePair> placements;
    // Streets and quays with pedestrian paths are stored separately.
    auto indexPool=[&](auto* source,bool treadable){
        if(!source)return;
        for(int i=0;i<source->GetSize();i++){
            auto* e=source->GetSlot(i);
            if(!e || e->bIsBIGBuilding)continue;
            auto* base=CModelInfo::GetModelInfo(e->GetModelIndex());
            if(!base || base->GetModelType()!=MITYPE_SIMPLE)continue;
            auto* m=static_cast<Model*>(base);
            if(linked.count(m) && m->m_numAtomics==1 && !m->m_firstDamaged &&
               !m->m_additive && !m->m_isSubway && !m->m_drawLast && !m->m_noZwrite &&
               m->GetObjectID()==-1)placements.emplace(m,SurfacePair{i,e->GetModelIndex(),treadable});
        }
    };
    indexPool(pool,false);
    indexPool(CPools::GetTreadablePool(),true);
    for(int i=0;i<pool->GetSize();i++){
        auto* b=pool->GetSlot(i);
        if(!b)continue;
        auto* m=CModelInfo::GetModelInfo(b->GetModelIndex());
        if(!m || !m->IsSimple())continue;
        auto* mi=static_cast<Model*>(m);
        if(mi->m_firstDamaged || mi->m_additive || mi->m_isSubway || mi->m_numAtomics!=1)continue;
        auto* name=mi->GetModelName();
        // Preserve the actual material and vertex lighting of matched
        // terrain across the handoff. A simplified proxy here can change
        // the colour of an entire quay in one frame.
        if(mi->m_isBigBuilding && mi->GetModelType()==MITYPE_SIMPLE &&
           (!_strnicmp(name,"LOD_land",8) || !_strnicmp(name,"LOD_maindrag",12) ||
            !_strnicmp(name,"LOD_customroad",14) || !_strnicmp(name,"LOD_overpass",12))){
            auto candidates=placements.equal_range(mi->GetRelatedModel());
            for(auto it=candidates.first;it!=candidates.second;++it){
                auto* d=it->second.entity();
                if(d && aligned(b,d)){
                    surfaces.emplace(b,it->second);
                    break;
                }
            }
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
    return row==models.end()?0:row->second.range;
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
    auto* a=select(mi,Gta2kHorizonLodDistance(d,limit(mi)));
    if(!a || !enabled || d>3000.f)return a;
    if(d<1200.f){
        auto pair=surfaces.find(ent);
        if(pair!=surfaces.end() && ent->GetIsOnScreen()){
            const auto key=pair->second;
            auto* detail=key.entity();
            if(!detail || !detail->bIsVisible || detail->GetModelIndex()!=key.id ||
               !aligned(ent,detail))return a;
            auto* m=mi->GetRelatedModel();
            if(!m || CModelInfo::GetModelInfo(key.id)!=m)return a;
            if(!CStreaming::ms_disableStreaming && CStreaming::ms_numModelsRequested<12)
                CStreaming::RequestModel(key.id,0);
            if(m->m_atomics[0]){
                if(auto* geometry=select(m,0.f)){
                    return geometry;
                }
            }
            return a;
        }
    }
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
