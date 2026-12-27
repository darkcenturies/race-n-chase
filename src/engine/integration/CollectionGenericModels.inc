#include <cctype>
static bool CollectionGenericName(const char* path,const char* expected)
{
    while(*path && *expected){
        char ch=*path++;
        if(ch=='/')ch='\\';
        if(std::toupper(static_cast<unsigned char>(ch))!=*expected++)return false;
    }
    return !*path && !*expected;
}
namespace {
struct CollectionGeometry {
    std::vector<std::pair<RpAtomic*,RpGeometry*>> targets;
    bool valid=true;
};
RpAtomic* CollectModelGeometry(RpAtomic* incoming,void* context)
{
    auto& batch=*static_cast<CollectionGeometry*>(context);
    char model[24]={};
    char* node=GetFrameNodeName(RpAtomicGetFrame(incoming));
    if(!node || std::strlen(node)>=sizeof(model)) return incoming;
    int lod=0;
    GetNameAndLOD(node,model,&lod);
    auto* info=CModelInfo::GetModelInfo(model,nil);
    if(!info) return incoming; // helper frame, also ignored by LoadModelFile
    if(!info->IsSimple() || lod<0 || lod>=3){batch.valid=false;return incoming;}
    auto* target=static_cast<CSimpleModelInfo*>(info)->m_atomics[lod];
    if(!target){batch.valid=false;return incoming;}
    batch.targets.emplace_back(target,RpAtomicGetGeometry(incoming));
    return incoming;
}
}
bool CollectionSetGenericGeometry(const char* mesh,const char* textures)
{
    auto* previous=RwTexDictionaryGetCurrent();
    const int slot=CTxdStore::FindTxdSlot("generic");
    if(slot<0)return false;
    auto* dictionary=textures?CFileLoader::LoadTexDictionary(textures):CTxdStore::GetSlot(slot)->texDict;
    if(!dictionary)return false;
    RwTexDictionarySetCurrent(dictionary);
    auto* stream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,mesh);
    auto* clump=stream && RwStreamFindChunk(stream,rwID_CLUMP,nil,nil)?RpClumpStreamRead(stream):nil;
    if(stream)RwStreamClose(stream,nil);
    RwTexDictionarySetCurrent(previous);
    CollectionGeometry batch;
    if(clump){
        InitClump(clump);
        RpClumpForAllAtomics(clump,CollectModelGeometry,&batch);
        if(batch.valid)for(auto& part:batch.targets)RpAtomicSetGeometry(part.first,part.second,0);
        RpClumpDestroy(clump);
    }
    if(textures)RwTexDictionaryDestroy(dictionary);
    return batch.valid && !batch.targets.empty();
}
