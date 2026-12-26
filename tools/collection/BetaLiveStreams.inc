// Resource readers hold the original image handles for the life of the game.
// Override the conversion step, including the return to a stock IMG entry.
#include "NodeName.h"
#include "VisibilityPlugins.h"
extern void InitClump(RpClump*);
namespace BetaStream {
namespace fs = std::filesystem;
using Bytes = std::vector<unsigned char>;
using Index = std::map<std::string,Bytes>;
static Index current, original;
static std::map<std::string,std::string> files;
static std::set<int> delayed;
static unsigned generation;
static bool pendingMap, pendingCars;
static fs::path lastRoot;
static int edits, collisions, placements;
static bool casinoCollision;

static std::string key(std::string s) {
    for (auto& ch : s) ch = char(tolower(static_cast<unsigned char>(ch)));
    return s;
}
static Bytes read(const fs::path& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    auto n = f.tellg();
    if (n <= 0 || n > 256*1024*1024) throw std::runtime_error("invalid live resource: "+path.string());
    Bytes data(static_cast<size_t>(n));
    f.seekg(0);
    if (!f.read((char*)data.data(), data.size())) throw std::runtime_error("short live resource");
    return data;
}
static void write(const fs::path& path,const Bytes& data) {
    auto tmp=path;
    tmp+=".live-new";
    if(fs::exists(tmp)) throw std::runtime_error("live temporary in use");
    std::ofstream f(tmp,std::ios::binary);
    f.write((const char*)data.data(),data.size());
    f.close();
    if (!f || !MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING)) {
        fs::remove(tmp);
        throw std::runtime_error("cannot switch "+path.string());
    }
}
static void image(Index& resources, fs::path img, const std::set<std::string>* want=nullptr) {
    auto dir=img; dir.replace_extension(".dir");
    std::ifstream table(dir,std::ios::binary), input(img,std::ios::binary);
    if (!table || !input) throw std::runtime_error("missing image "+img.string());
    struct Entry { uint32 offset, size; char name[24]; } record;
    while(table.read((char*)&record,sizeof(record))){
        if(!memchr(record.name,0,sizeof(record.name))) continue;
        auto name=key(record.name);
        if(name.size()<=4 || (name.substr(name.size()-4)!=".dff" && name.substr(name.size()-4)!=".txd"))continue;
        if(want && !want->count(name))continue;
        if(!record.size || record.size>65536 || name.find_first_of("\\/:")!=std::string::npos) continue;
        auto& dst=resources[name];
        dst.resize(record.size*2048);
        input.seekg(uint64_t(record.offset)*2048);
        if(!input.read((char*)dst.data(),dst.size())) throw std::runtime_error("invalid live image range");
    }
}
static Index layers(const fs::path& root) {
    Index result;
    std::ifstream list(root/"data/gta3.dat");
    std::string line, tag, file;
    while(std::getline(list,line)){
        std::istringstream row(line);
        if((row>>tag>>file) && key(tag)=="cdimage" && key(file).find("gta3.img")==std::string::npos)
            image(result,root/file);
    }
    // A composition can reference existing unpacked winners directly. Keep
    // using the bytes captured here so later edits cannot change this generation.
    const auto sources=root/"collection-stream-sources.txt";
    if(fs::exists(sources)){
        std::ifstream index(sources);
        if(!index)throw std::runtime_error("missing live resource list");
        while(std::getline(index,line)){
            const auto tab=line.find('\t');
            const auto name=key(line.substr(0,tab));
            if(tab==std::string::npos || name.size()<=4 || name.find_first_of("\\/:")!=std::string::npos ||
               (name.substr(name.size()-4)!=".txd" && name.substr(name.size()-4)!=".dff"))
                throw std::runtime_error("invalid live resource name");
            const auto source=fs::u8path(line.substr(tab+1));
            if(!source.is_absolute())throw std::runtime_error("invalid live resource location");
            result[name]=read(source);
        }
        if(!index.eof())throw std::runtime_error("incomplete live resource list");
    }
    const auto streams=root/"modloader/collection-streams/gta3.img";
    if (fs::exists(streams)) for(const auto& item : fs::directory_iterator(streams)){
        const auto ext=key(item.path().extension().string());
        if (ext==".txd" || ext==".dff") result[key(item.path().filename().string())]=read(item.path());
    }
    return result;
}
static int slot(const std::string& name,bool create) {
    const auto stem=name.substr(0,name.size()-4);
    if(name.substr(name.size()-4)==".txd") {
        int n=CTxdStore::FindTxdSlot(stem.c_str());
        if(n<0 && create) n=CTxdStore::AddTxdSlot(stem.c_str());
        return n<0?-1:n+STREAM_OFFSET_TXD;
    }
    int id=-1;
    return CModelInfo::GetModelInfo(stem.c_str(),&id)?id:-1;
}
static bool evict(int id) {
    if(id<0 || !CStreaming::HasModelLoaded(id)) return true;
    // MODELFILE groups (including wheels and weapons) have no CD sector.
    if(!CStreaming::ms_aInfoForModel[id].GetCdSize())return true;
    if(id<STREAM_OFFSET_TXD){
        auto* m=CModelInfo::GetModelInfo(id);
        if(!m || m->GetNumRefs())return false;
        if(m->GetModelType()==MITYPE_VEHICLE){
            for(auto& v:CStreaming::ms_vehiclesLoaded)if(v==id){ v=-1; --CStreaming::ms_numVehiclesLoaded; }
        }
        CStreaming::RemoveModel(id);
    }else{
        if(CTxdStore::GetNumRefs(id-STREAM_OFFSET_TXD))return false;
        CStreaming::RemoveModel(id);
    }
    return true;
}
static void drain() {
    for(auto it=delayed.begin();it!=delayed.end();) {
        const int id=*it;
        const auto flags=CStreaming::ms_aInfoForModel[id].m_flags;
        if(!evict(id)){++it;continue;}
        it=delayed.erase(it);
        if(flags & STREAMFLAGS_CANT_REMOVE)CStreaming::RequestModel(id,flags);
    }
}
static const char* find(const char* model,bool txd){
    if (!model || files.empty()) return nullptr;
    auto it=files.find(key(model)+(txd?".txd":".dff"));
    return it==files.end()?nullptr:it->second.c_str();
}
static constexpr char cityDat[]="collection-live/city.dat";
static Index colData(const fs::path& root, bool vehicles, bool stageIslands=false) {
    Index result;
    std::ifstream dat(root/"data/gta3.dat");
    std::string line,tag,path,islands;
    std::vector<fs::path> paths;
    if(vehicles)paths.emplace_back(root/"models/coll/vehicles.col");
    while (std::getline(dat,line)){
        std::istringstream row(line);
        int level;
        if (!(row>>tag>>level>>path) || key(tag)!="colfile") continue;
        auto p=key(path);
        std::replace(p.begin(),p.end(),'\\','/');
        if((vehicles ? p.find("data/mods/") : p.find("data/maps/"))!=0)continue;
        paths.emplace_back(root/p);
        // Low island loading reopens sector files after each crossing. Its DAT
        // reader works from the session, while the composer's sibling directory
        // is disposable. Keep a stable file only for a changed sector.
        if(stageIslands && level>0) {
            const auto bytes=read(root/p);
            if(!fs::is_regular_file(p) || bytes!=read(p)) {
                p="collection-live/city"+std::to_string(paths.size())+".col";
                if(!fs::is_regular_file(p) || bytes!=read(p))write(p,bytes);
            }
            islands+="COLFILE "+std::to_string(level)+" "+p+"\n";
        }
    }
    if(stageIslands) {
        if(islands.empty())throw std::runtime_error("missing city collision sectors");
        write(cityDat,Bytes(islands.begin(),islands.end()));
    }
    for (auto& col:paths) {
        if(!fs::is_regular_file(col))continue;
        std::ifstream in(col,std::ios::binary);
        Bytes data;
        for(;;) {
            auto status=re3col::Next([&](uint8_t* b,uint32_t n){
                in.read((char*)b,n); return int(in.gcount());
            },data);
            if(status==re3col::Result::End) break;
            if(status!=re3col::Result::Record) throw std::runtime_error("invalid live col "+col.string());
            data[23]=0;
            result[key((char*)data.data())]=data;
        }
    }
    return result;
}
static Index previousCol[2], deferredCol;
static void updateCol(Index& records,bool vehicles) {
    auto& old=previousCol[vehicles];
    collisions=0;
    if(!vehicles)casinoCollision=false;
    for(auto& pair:records){
        auto& bytes=pair.second;
        auto last=old.find(pair.first);
        if(last!=old.end() && last->second==bytes) continue;
        auto* mi=CModelInfo::GetModelInfo(pair.first.c_str(),nullptr);
        if(!mi || (!vehicles && !mi->IsSimple())) continue;
        if(vehicles){
            if(mi->GetModelType()!=MITYPE_VEHICLE)continue;
            // Keep a referenced vehicle's body and collision together.
            if(mi->GetNumRefs()){
                deferredCol[pair.first]=bytes;
                continue;
            }
            deferredCol.erase(pair.first);
        }
        auto* c=mi->GetColModel();
        if(!c || !mi->DoesOwnColModel()){
            c=new CColModel;
            mi->SetColModel(c,true);
        }else{
            if(c->trianglePlanes){
                CCollision::ms_colModelCache.Remove(c->GetLinkPtr());
                c->RemoveTrianglePlanes();
            }
            c->RemoveCollisionVolumes();
        }
        CFileLoader::LoadCollisionModel(bytes.data()+24,*c,(char*)bytes.data());
        if(!vehicles && pair.first=="casino")casinoCollision=true;
        ++collisions;
    }
    old.swap(records);
}
// DEFAULT.DAT loads these permanent templates separately from GTA3.IMG.
// Validate the full set before changing a single atomic. A private MISC.TXD
// keeps the other textures in the live generic dictionary untouched.
struct Part {
    std::string frame, face;
    RpAtomic* target;
    RpGeometry* geometry = nullptr;
};
static bool refreshParts(const fs::path& root, const char* file, std::vector<Part>& parts, bool wheels) {
    const auto mesh=(root/"models/generic"/file).string();
    const auto textures=(root/"models/misc.txd").string();
    auto* dict=CFileLoader::LoadTexDictionary(textures.c_str());
    if(!dict)return false;
    auto* previous=RwTexDictionaryGetCurrent();
    RwTexDictionarySetCurrent(dict);
    auto* stream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,mesh.c_str());
    auto* clump=stream && RwStreamFindChunk(stream,rwID_CLUMP,nil,nil)?RpClumpStreamRead(stream):nil;
    if(stream)RwStreamClose(stream,nil);
    RwTexDictionarySetCurrent(previous);
    if(clump) {
        InitClump(clump);
        RpClumpForAllAtomics(clump,[](RpAtomic* incoming,void* context) {
            const char* name=GetFrameNodeName(RpAtomicGetFrame(incoming));
            for(auto& wheel:*static_cast<std::vector<Part>*>(context))
                if(name && !_stricmp(wheel.frame.c_str(),name))wheel.geometry=RpAtomicGetGeometry(incoming);
            return incoming;
        },&parts);
    }
    auto* tyre=RwTexDictionaryFindNamedTexture(dict,"tyre64a");
    const bool ready=(!wheels || (tyre && RwTextureGetRaster(tyre))) &&
        std::all_of(parts.begin(),parts.end(),[&](const Part& wheel) {
            auto* face=RwTexDictionaryFindNamedTexture(dict,wheel.face.c_str());
            if(!face || !RwTextureGetRaster(face) || !wheel.geometry)return false;
            bool rim=false, tread=false;
            for(int i=0;i<wheel.geometry->matList.numMaterials;++i) {
                auto* texture=RpMaterialGetTexture(RpGeometryGetMaterial(wheel.geometry,i));
                rim |= texture==face;
                tread |= texture==tyre;
            }
            return wheels ? (rim && tread) : rim;
        });
    if(ready)for(auto& part:parts)RpAtomicSetGeometry(part.target,part.geometry,0);
    if(clump)RpClumpDestroy(clump);
    RwTexDictionaryDestroy(dict);
    return ready;
}
static bool refreshWheels(const fs::path& root) {
    // The active vehicle IDE also selects each wheel template. Replaying the
    // whole IDE would duplicate model slots and traffic spawn registrations.
    struct Assignment { CVehicleModelInfo* model; int wheel; float scale; };
    std::vector<Assignment> changed;
    std::ifstream ide(root/"data/default.ide");
    std::string line;
    while(std::getline(ide,line)) {
        std::replace(line.begin(),line.end(),',',' ');
        std::istringstream row(line);
        std::string name,txd,type,handling,label,group,frequency,level,components;
        int id,wheel;
        float scale;
        if(!(row>>id>>name>>txd>>type) || key(type)!="car")continue;
        if(!(row>>handling>>label>>group>>frequency>>level>>components>>wheel>>scale) ||
           id<0 || id>=MODELINFOSIZE || !(scale>0.f && scale<10.f))return false;
        auto* info=CModelInfo::GetModelInfo(id);
        if(!info || info->GetModelType()!=MITYPE_VEHICLE || key(info->GetModelName())!=key(name))continue;
        auto* car=static_cast<CVehicleModelInfo*>(info);
        if(car->m_wheelId==wheel && car->m_wheelScale==scale)continue;
        if(wheel!=-1
#ifdef EX_VEHICLE_LOADER
           && wheel!=89
#endif
        ) {
            auto* part=wheel>=0 && wheel<MODELINFOSIZE?CModelInfo::GetModelInfo(wheel):nullptr;
            if(!part || !part->IsSimple() || !part->GetRwObject())return false;
        }
        changed.push_back({car,wheel,scale});
    }
    if(!ide.eof())return false;
    std::vector<Part> wheels;
    const bool sport=CollectionFeatures::Component("sport-rims",false);
    for(auto* name:{"wheel_sport","wheel_saloon","wheel_lightvan","wheel_classic",
                    "wheel_alloy","wheel_lighttruck","wheel_smallcar"}) {
        auto* info=CModelInfo::GetModelInfo(name,nullptr);
        if(!info || !info->IsSimple())return false;
        auto* model=static_cast<CSimpleModelInfo*>(info);
        if(model->m_numAtomics!=2)return false;
        for(int lod=0;lod<2;++lod) {
            if(!model->m_atomics[lod])return false;
            wheels.push_back({std::string(name)+"_l"+std::to_string(lod),
                std::string(sport?"wheel_sport":name)+"64",model->m_atomics[lod]});
        }
    }
    if(!refreshParts(root,"wheels.dff",wheels,true))return false;
    for(const auto& item:changed){
        item.model->m_wheelId=item.wheel;
        item.model->m_wheelScale=item.scale;
    }
    return true;
}
static fs::path pendingWeapons;
static bool refreshWeapons(const fs::path& root) {
    std::vector<Part> parts;
    for(int id : {MI_COLT, MI_UZI}) {
        auto* info=CModelInfo::GetModelInfo(id);
        if(!info || !info->IsSimple())return false;
        auto* model=static_cast<CSimpleModelInfo*>(info);
        if(!model->m_atomics[0])return false;
        parts.push_back({id==MI_COLT?"colt45_l0":"uzi_l0",
                         id==MI_COLT?"colt_all":"uzi_all",model->m_atomics[0]});
    }
    if(!refreshParts(root,"weapons.dff",parts,false))return false;
    // Held weapons are clones. Rebind the model without reloading any
    // weapon data or changing the slot, ammunition or attack state.
    auto* pool=CPools::GetPedPool();
    for(int i=pool->GetSize()-1;i>=0;--i) {
        auto* ped=pool->GetSlot(i);
        if(!ped || !ped->GetClump())continue;
        int id=ped->m_wepModelID;
        if(id!=MI_COLT && id!=MI_UZI)continue;
        ped->RemoveWeaponModel(id);
        ped->AddWeaponModel(id);
    }
    edits=int(parts.size());
    return true;
}
// Model creation callbacks also affect clones already in the scene. Swap the
// geometry shared by matching atomics without replacing an entity, clump,
// animation association, damage flag, attached weapon or vehicle frame.
using GeometryMap = std::map<RpGeometry*,RpGeometry*>;
static void rebind(RpAtomic* atomic,const GeometryMap& replacements){
    const auto it=replacements.find(RpAtomicGetGeometry(atomic));
    if(it!=replacements.end() && it->second!=it->first)RpAtomicSetGeometry(atomic,it->second,0);
}
static void rebindInstances(int id,GeometryMap& replacements) {
    auto visit=[&](auto* pool) {
        for(int i=0;i<pool->GetSize();++i){
            auto* item=pool->GetSlot(i);
            if(!item || item->GetModelIndex()!=id || !item->m_rwObject)continue;
            if(RwObjectGetType(item->m_rwObject)==rpATOMIC)rebind(item->GetAtomic(),replacements);
            else if(RwObjectGetType(item->m_rwObject)==rpCLUMP)
                RpClumpForAllAtomics(item->GetClump(),[](RpAtomic* atomic,void* context){
                    rebind(atomic,*static_cast<GeometryMap*>(context));
                    return atomic;
                },&replacements);
        }
    };
    const auto type=CModelInfo::GetModelInfo(id)->GetModelType();
    if(type==MITYPE_VEHICLE)visit(CPools::GetVehiclePool());
    else if(type==MITYPE_PED)visit(CPools::GetPedPool());
    else {
        visit(CPools::GetObjectPool());
        visit(CPools::GetBuildingPool());
        visit(CPools::GetDummyPool());
        visit(CPools::GetTreadablePool());
    }
}
using PartsByFrame=std::map<std::string,std::vector<RpGeometry*>>;
static PartsByFrame partsByFrame(RpClump* model) {
    PartsByFrame parts;
    RpClumpForAllAtomics(model,[](RpAtomic* atomic,void* context){
        const auto* name=GetFrameNodeName(RpAtomicGetFrame(atomic));
        auto& table=*static_cast<PartsByFrame*>(context);
        const auto damage=CVisibilityPlugins::GetAtomicId(atomic)&(ATOMIC_FLAG_DAM|ATOMIC_FLAG_OK);
        table[key(name?name:"")+std::to_string(damage)].push_back(RpAtomicGetGeometry(atomic));
        return atomic;
    },&parts);
    return parts;
}
static void mapClump(RpClump* old,RpClump* fresh,GeometryMap& replacements) {
    const auto next=partsByFrame(fresh);
    for(const auto& item:partsByFrame(old)) {
        auto found=next.find(item.first);
        if(found==next.end())continue;
        for(size_t n=0;n<item.second.size() && n<found->second.size();++n)
            replacements[item.second[n]]=found->second[n];
    }
}
struct Resident {
    RpClump *mesh=nullptr,*lod=nullptr;
    RwTexDictionary* textures=nullptr;
    ~Resident(){
        if(mesh)RpClumpDestroy(mesh);
        if(lod)RpClumpDestroy(lod);
        if(textures)RwTexDictionaryDestroy(textures);
    }
    bool decode(Bytes& bytes,bool dictionary,bool pedestrian) {
        RwMemory mem{bytes.data(),static_cast<uint32>(bytes.size())};
        auto* stream=RwStreamOpen(rwSTREAMMEMORY,rwSTREAMREAD,&mem);
        if(!stream)return false;
        if(dictionary){
            if(RwStreamFindChunk(stream,rwID_TEXDICTIONARY,nil,nil))
                textures=RwTexDictionaryGtaStreamRead(stream);
        }else if(RwStreamFindChunk(stream,rwID_CLUMP,nil,nil)){
            mesh=RpClumpStreamRead(stream);
            if(mesh && pedestrian && RwStreamFindChunk(stream,rwID_CLUMP,nil,nil))lod=RpClumpStreamRead(stream);
        }
        RwStreamClose(stream,&mem);
        return dictionary ? textures!=nullptr : mesh!=nullptr;
    }
    bool compatible(CPedModelInfo* ped) {
#ifdef PED_SKIN
        if(!!IsClumpSkinned(mesh)!=!!IsClumpSkinned(ped->m_clump))return false;
        if(IsClumpSkinned(mesh)){
            const auto* a=GetAnimHierarchyFromClump(ped->m_clump);
            const auto* b=GetAnimHierarchyFromClump(mesh);
            if(!a || !b || a->numNodes!=b->numNodes)return false;
            for(int i=0;i<a->numNodes;++i)
                if(a->nodeInfo[i].id!=b->nodeInfo[i].id || a->nodeInfo[i].flags!=b->nodeInfo[i].flags)return false;
        }
#endif
        return true;
    }
    void install(int id) {
        if(textures){
            auto& target=CTxdStore::GetSlot(id-STREAM_OFFSET_TXD)->texDict;
            if(RwTexDictionaryGetCurrent()==target)RwTexDictionarySetCurrent(textures);
            std::swap(textures,target);
            return;
        }
        auto* info=CModelInfo::GetModelInfo(id);
        GeometryMap replacements;
        if(info->IsSimple()) {
            InitClump(mesh);
            auto* model=static_cast<CSimpleModelInfo*>(info);
            struct Context { CSimpleModelInfo* model; GeometryMap* changes; } ctx{model,&replacements};
            RpClumpForAllAtomics(mesh,[](RpAtomic* atomic,void* data){
                auto& ctx=*static_cast<Context*>(data);
                auto* name=GetFrameNodeName(RpAtomicGetFrame(atomic));
                const auto frame=key(name?name:"");
                auto pos=frame.rfind("_l");
                int n=pos==std::string::npos?0:std::atoi(frame.c_str()+pos+2);
                if(n<0 || n>=ctx.model->m_numAtomics || !ctx.model->m_atomics[n])return atomic;
                auto* target=ctx.model->m_atomics[n];
                // Let the same registered callbacks process a fresh source mesh.
                ctx.model->SetAtomic(n,atomic);
                ctx.model->m_atomics[n]=target;
                ctx.model->RemoveTexDictionaryRef();
                (*ctx.changes)[RpAtomicGetGeometry(target)]=RpAtomicGetGeometry(atomic);
                RpAtomicSetGeometry(target,RpAtomicGetGeometry(atomic),0);
                return atomic;
            },&ctx);
            rebindInstances(id,replacements);
        }else if(info->GetModelType()==MITYPE_VEHICLE) {
            auto* model=static_cast<CVehicleModelInfo*>(info);
            CVehicleModelInfo previous=*model;
            InitClump(mesh);
            model->SetClump(mesh);
            mesh=nullptr;
            mapClump(previous.m_clump,model->m_clump,replacements);
            for(int i=0;i<model->m_numComps && i<previous.m_numComps;++i)
                replacements[RpAtomicGetGeometry(previous.m_comps[i])]=RpAtomicGetGeometry(model->m_comps[i]);
            rebindInstances(id,replacements);
            previous.DeleteRwObject();
        }else if(info->GetModelType()==MITYPE_PED) {
            auto* model=static_cast<CPedModelInfo*>(info);
            CPedModelInfo previous=*model;
            model->m_hitColModel=nullptr;
#ifdef PED_SKIN
            model->m_head=model->m_lhand=model->m_rhand=nullptr;
#endif
            model->SetClump(mesh);
            mesh=nullptr;
            if(lod) {
                InitClump(lod);
                int count=0;
                RpClumpForAllAtomics(lod,[](RpAtomic* a,void* n){++*static_cast<int*>(n);return a;},&count);
                if(count<=16)model->SetLowDetailClump(lod);
            }
            mapClump(previous.m_clump,model->m_clump,replacements);
            rebindInstances(id,replacements);
            previous.DeleteRwObject();
        }
    }
};
// Decode every referenced replacement before releasing resident data. Models
// with an incompatible skeleton retain their old rig until the last user exits.
static bool refreshResident(std::set<int>& models,Index& next,const fs::path& base,bool all=false) {
    std::map<int,std::string> names;
    std::set<std::string> stock;
    for(int id:models) {
        if(!CStreaming::HasModelLoaded(id) || !CStreaming::ms_aInfoForModel[id].GetCdSize())continue;
        if(id>=STREAM_OFFSET_TXD){
            if(!CTxdStore::GetNumRefs(id-STREAM_OFFSET_TXD))continue;
            names[id]=key(CTxdStore::GetTxdName(id-STREAM_OFFSET_TXD))+".txd";
        }else{
            auto* mi=CModelInfo::GetModelInfo(id);
            if(!mi || (!all && !mi->GetNumRefs()) || !mi->GetRwObject() ||
               !(mi->IsSimple() || mi->GetModelType()==MITYPE_VEHICLE || mi->GetModelType()==MITYPE_PED))continue;
            names[id]=key(mi->GetModelName())+".dff";
        }
        if(!next.count(names[id]))stock.insert(names[id]);
    }
    Index fallback;
    if(!stock.empty())image(fallback,base/"models/gta3.img",&stock);
    std::map<int,Resident> ready;
    for(auto it=names.rbegin();it!=names.rend();++it) {
        const auto id=it->first;
        auto& source=next.count(it->second)?next:fallback;
        auto bytes=source.find(it->second);
        if(bytes==source.end()){
            if(all)return false;
            continue;
        }
        auto& entry=ready[id];
        if(id>=STREAM_OFFSET_TXD){
            if(!entry.decode(bytes->second,true,false))return false;
            continue;
        }
        auto* model=CModelInfo::GetModelInfo(id);
        const auto dict=ready.find(model->GetTxdSlot()+STREAM_OFFSET_TXD);
        auto* old=RwTexDictionaryGetCurrent();
        if(dict!=ready.end())RwTexDictionarySetCurrent(dict->second.textures);
        else CTxdStore::SetCurrentTxd(model->GetTxdSlot());
        const bool ped=model->GetModelType()==MITYPE_PED;
        bool ok=entry.decode(bytes->second,false,ped && id!=MI_PLAYER);
        RwTexDictionarySetCurrent(old);
        if(!ok)return false;
        if(ped && !entry.compatible(static_cast<CPedModelInfo*>(model)))ready.erase(id);
    }
    for(auto it=ready.rbegin();it!=ready.rend();++it){
        it->second.install(it->first);
        models.erase(it->first);
        delayed.erase(it->first);
    }
    return true;
}
static fs::path launchLayers() {
    const fs::path classic="collection-live/classic-base";
    const auto base=fs::is_directory(classic)?classic:fs::path(".");
    if(!generation){
        original=layers(base);
        current=original;
        ++generation;
    }
    return base;
}
// A pure creation callback has no files to recompose. Read the active
// source meshes, never a previously edited instance, on both switch edges.
static bool refreshHook(const char* target) {
    if(FrontEndMenuManager.m_bGameNotLoaded)return true;
    CFileMgr::SetDir("");
    CStreaming::FlushChannels();
    std::set<int> models;
    if(*target=='*') {
        for(int i=0;i<MODELINFOSIZE;++i) {
            auto* mi=CModelInfo::GetModelInfo(i);
            if(mi && mi->GetModelType()==MITYPE_VEHICLE && CStreaming::HasModelLoaded(i))models.insert(i);
        }
    }else{
        const int id=slot(std::string(target)+".dff",false);
        if(id>=0 && CStreaming::HasModelLoaded(id))models.insert(id);
    }
    if(models.empty())return true;
    const auto base=launchLayers();
    const int count=int(models.size());
    if(!refreshResident(models,current,base,true) || !models.empty())return false;
    edits=count;
    return true;
}
static bool select(const fs::path& root,bool placement,bool vehicles,bool radar,const char* target=nullptr) {
    const auto base=launchLayers();
    placements=0;
    Index next=layers(root);
    std::set<std::string> changed, stock;
    for(auto& p:current)if(!next.count(p.first))changed.insert(p.first);
    for(auto& p:next){
        auto prev=current.find(p.first);
        if(prev==current.end() || prev->second!=p.second)changed.insert(p.first);
    }
    Index fallback;
    for(auto& name:changed)if(!next.count(name) && original.count(name))stock.insert(name);
    if(!stock.empty())image(fallback,base/"models/gta3.img",&stock);
    const auto folder=fs::path("collection-live")/"beta-stream";
    fs::create_directories(folder);
    auto prepared=files;
    for(const auto& name:changed){
        const auto it=next.find(name), org=original.find(name);
        if((it==next.end() && !fallback.count(name)) ||
           (it!=next.end() && org!=original.end() && it->second==org->second)){
            prepared.erase(name);
            continue;
        }
        // Do not overwrite any file still bound by the running generation.
        auto path=folder/name;
        if(prepared.count(name) && prepared.at(name)==path.string()){
            fs::create_directories(folder/"next");
            path=folder/"next"/name;
        }
        write(path,it!=next.end()?it->second:fallback.at(name));
        prepared[name]=path.string();
    }
    const bool playing=!FrontEndMenuManager.m_bGameNotLoaded;
    Index col[2];
    for(bool cars:{false,true})if(cars?vehicles:placement) {
        if(previousCol[cars].empty())previousCol[cars]=colData(base,cars);
        col[cars]=colData(root,cars,!cars && playing);
    }
    std::map<int,int> pinned;
    lastRoot=root;
    if(!playing) {
        pendingMap |= placement;
        pendingCars |= vehicles;
    }
    if(playing) {
        CStreaming::FlushChannels();
        if(vehicles && !refreshWheels(root))return false;
        if(placement) {
            CStreaming::DeleteAllRwObjects();
            auto* pool=CPools::GetBuildingPool();
            for(int i=0;i<pool->GetSize();++i){
                auto* b=pool->GetSlot(i);
                if(b && b->bIsBIGBuilding)b->DeleteRwObject();
            }
        }
        if(radar) CRadar::RemoveRadarSections();
        std::set<int> models;
        for(const auto& name:changed) {
            int id=slot(name,false);
            if(id>=0) models.insert(id);
        }
        if(target && *target!='*'){
            int affected=slot(std::string(target)+".dff",false);
            if(affected>=0)models.insert(affected);
        }
        for(int i=0;i<MODELINFOSIZE;++i) {
            auto* mi=CModelInfo::GetModelInfo(i);
            if(!mi || !CStreaming::HasModelLoaded(i))continue;
            if(models.count(mi->GetTxdSlot()+STREAM_OFFSET_TXD) ||
               ((vehicles || (target && *target=='*')) && mi->GetModelType()==MITYPE_VEHICLE))
                models.insert(i);
        }
        if(!refreshResident(models,next,base))return false;
        // Only map slots may be evicted here. Permanent wheel templates
        // must still exist when a vehicle is recreated.
        if(placement)BetaStaticSlots(models);
        for(int i:models){
            if(!CStreaming::HasModelLoaded(i))continue;
            const auto flags=CStreaming::ms_aInfoForModel[i].m_flags;
            if(!evict(i))delayed.insert(i);
            else if(flags & STREAMFLAGS_CANT_REMOVE)pinned[i]=flags;
        }
        if(placement && !BetaLivePlacement(root.string().c_str()))return false;
        if(vehicles)updateCol(col[1],true);
        if(placement)updateCol(col[0],false);
        if(placement) {
            BetaLivePlacementFinish();
            // CGame::aDatFile is only read by LoadCollisionFromDatFile.
            static_assert(sizeof(cityDat)<=sizeof(CGame::aDatFile));
            std::memcpy(CGame::aDatFile,cityDat,sizeof(cityDat));
            placements=BetaMapEdits();
        }
    }
    files.swap(prepared);
    current.swap(next);
    edits=int(changed.size());
    ++generation;
    if(playing){
        // Extra definitions may have no backing sector at startup. Use a single
        // valid read as the carrier, then convert the staged loose file.
        for(auto& p:files) {
            int i=slot(p.first,true);
            if(i>=0 && !CStreaming::ms_aInfoForModel[i].GetCdSize())
                CStreaming::ms_aInfoForModel[i].SetCdPosnAndSize(0,1);
        }
        for(auto p:pinned)CStreaming::RequestModel(p.first,p.second);
        if(!pinned.empty())CStreaming::LoadAllRequestedModels(false);
        if(placement && FindPlayerPed()){
            CStreaming::RequestBigBuildings(LEVEL_GENERIC);
            CStreaming::LoadScene(FindPlayerPed()->GetPosition());
        }
        if(radar && FindPlayerPed()) {
            CRadar::StreamRadarSections(FindPlayerPed()->GetPosition());
            CStreaming::LoadAllRequestedModels(false);
        }
    }
    return true;
}
}
void BetaLiveStreamsShutdown() {
    using namespace BetaStream;
    // New Game recreates the pools and reads the launch DAT once more. Reapply
    // the selected layers on the first playable frame against that baseline.
    pendingMap |= !previousCol[0].empty();
    pendingCars |= !previousCol[1].empty();
    previousCol[0].clear();
    previousCol[1].clear();
    deferredCol.clear();
    delayed.clear();
}
void BetaReleaseUnused() {
    using namespace BetaStream;
    if(!delayed.empty())drain();
    if(!deferredCol.empty() && !FrontEndMenuManager.m_bGameNotLoaded){
        Index ready;
        for(auto& row:deferredCol){
            auto* mi=CModelInfo::GetModelInfo(row.first.c_str(),nullptr);
            if(mi && !mi->GetNumRefs())ready[row.first]=row.second;
        }
        if(!ready.empty()){
            // The deferred rows already belong to the desired generation.
            auto all=std::move(previousCol[1]);
            previousCol[1].clear();
            updateCol(ready,true);
            previousCol[1]=std::move(all);
        }
    }
    if(!pendingWeapons.empty() && !FrontEndMenuManager.m_bGameNotLoaded && FindPlayerPed()){
        auto root=pendingWeapons;
        pendingWeapons.clear();
        if(!refreshWeapons(root))std::ofstream("live-errors.txt",std::ios::app)<<"title menu weapons failed\n";
    }
    if((pendingMap || pendingCars) && !FrontEndMenuManager.m_bGameNotLoaded && FindPlayerPed()){
        // The title menu may have saved a choice before world pools existed.
        // Consume it on the first playable frame, once, outside LoadScene.
        bool map=pendingMap, cars=pendingCars;
        pendingMap=pendingCars=false;
        CFileMgr::SetDir("");
        try {
            if((map && !select(lastRoot,true,false,false)) || (cars && !select(lastRoot,false,true,false)))
                throw std::runtime_error("invalid staged placements");
        }catch(const std::exception& ex) {
            std::ofstream("live-errors.txt",std::ios::app)<<"title menu "<<ex.what()<<"\n";
        }
    }
}
