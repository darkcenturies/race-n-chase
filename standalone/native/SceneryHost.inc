#include "ModelServices.h"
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
    Mesh detail,far;
    void clear(){ detail.release();far.release(); }
};
static std::unordered_map<Model*,Entry> models;
static std::vector<int> buildings;
static int reduced,roofs,drawn;
static bool verify;

static void reset(){
    for(auto& row:models)row.second.clear();
    models.clear();
    buildings.clear();
    reduced=roofs=0;
    ready=false;
}

static void prepare(){
    if(ready)return;
    ready=true;
    verify=CollectionVerifying();
    enabled=ScenerySetting(-1);
    if(verify)if(auto* log=fopen("verify-scenery.txt","w")){
        fprintf(log,"enabled=%d\n",int(enabled));
        fclose(log);
    }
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
    for(int i=0;i<pool->GetSize();i++){
        auto* b=pool->GetSlot(i);
        if(!b)continue;
        auto* m=CModelInfo::GetModelInfo(b->GetModelIndex());
        if(!m || !m->IsSimple())continue;
        auto* mi=static_cast<Model*>(m);
        if(mi->m_firstDamaged || mi->m_additive || mi->m_isSubway || mi->m_numAtomics!=1)continue;
        auto* name=mi->GetModelName();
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
    if(verify)if(auto* log=fopen("verify-scenery.txt","a")){
        fprintf(log,"models=%zu placements=%zu linked=%zu\n",models.size(),buildings.size(),linked.size());
        fclose(log);
    }
}
static float range(Model* mi){
    if(!enabled)return 0;
    auto row=models.find(mi);
    return row==models.end()?0:row->second.range;
}
static float limit(Model* mi){
    return Max(mi->GetLargestLodDistance(),range(mi));
}
static RpAtomic* select(Model* mi,float d){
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
        cache.release();
        cache.source=a;
        int added=0;
        auto* base=RpAtomicGetGeometry(a);
        auto* g=generate(modelServices(),base,far,e.roof,&added);
        if(g){
            cache.variant=RpAtomicCreate();
            if(cache.variant){
                RpAtomicSetGeometry(cache.variant,g,0);
                if(far && g->numTriangles<base->numTriangles)reduced++;
                if(added)roofs++;
                if(verify){
                    if(auto* log=fopen("verify-scenery.txt","a")){
                        fprintf(log,"%s far=%d tris=%d->%d cap=%d\n",mi->GetModelName(),int(far),
                                base->numTriangles,g->numTriangles,added);
                        fclose(log);
                    }
                }
            }
            g->destroy();
        }
    }
    if(far && ++drawn==1 && verify && reduced==0 && roofs==0){
        static int samples;
        if(samples++<5)if(auto* log=fopen("verify-scenery.txt","a")){
            fprintf(log,"far %s %.1f\n",mi->GetModelName(),d);
            fclose(log);
        }
    }
    return cache.variant?cache.variant:a;
}
static RpAtomic* shell(Model* mi,float d,CEntity* ent){
    auto* a=select(mi,Gta2kHorizonLodDistance(d,limit(mi)));
    if(!a || !enabled || d>3000.f)return a;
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
    return cache.variant?cache.variant:cache.source;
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
