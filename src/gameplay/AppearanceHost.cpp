#if !defined(GTA2K_APPEARANCE_HEADLESS)
#define WITHD3D
#endif
#include "common.h"
#include "AppearanceHost.h"
#define COLLECTION_SHARED_APPEARANCES
#include "CollectionFeatures.h"
#include "ModData.h"
#include "RncPlugin.h"
const Re3AppearanceService* CollectionAppearanceService() {
    const auto* path=_wgetenv(L"GTA_COLLECTION_MOD_MENU");
    if (!path || !*path) return nullptr;
    static const auto* catalogue = [path] {
        const auto start=RncPlugin::resolve<const Re3AppearanceService*(*)(const wchar_t*)>("Appearance","Start");
        return start ? start(path) : nullptr;
    }();
    return catalogue;
}
#include "CollectionModMenu.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "StockSkinArchive.h"
#include <filesystem>
#include "FileMgr.h"
#include "RwHelper.h"
#include "StockPlayerModel.h"
#include "NodeName.h"
#include "RpAnimBlend.h"
#include "AnimBlendClumpData.h"
#include "AnimBlendAssociation.h"
#include "AnimBlendHierarchy.h"
#include "Ped.h"
#include "World.h"
#include "PlayerInfo.h"
#include "ModelInfo.h"
#include "ModelIndices.h"
#include "VisibilityPlugins.h"
#include "PlayerSkin.h"
#include "PreviewHost.h"
#include "Bones.h"
#include "CharacterHost.h"
#include "CutsceneMgr.h"
#include <string>
#include <vector>
#include <memory>
#include "rtbmp.h"
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
#if defined(RW_D3D11) && !defined(GTA2K_APPEARANCE_HEADLESS)
namespace rw { Texture* ExchangeStreamAtlas(Texture*); }
#endif
namespace {
const Re3AppearanceService* Service(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(appearances) || !campaign->appearances)return nullptr;
    const auto* api=campaign->appearances;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}

// Character selection is available in every collection profile. Scene actors
// still resolve through the campaign that owns the running scene.
const Re3AppearanceService* SelectionService(){
#ifdef COLLECTION_SHARED_APPEARANCES
    if(const auto* api=CollectionAppearanceService())return api;
#endif
    return Service();
}

#ifdef RW_D3D11
constexpr auto RenderAppearance = &AtomicDefaultRenderCallBack;
constexpr auto RenderTexturedAppearance = &CVisibilityPlugins::RenderPlayerCB;
#else
RpAtomic* RenderAppearanceWith(RpAtomic* atomic,RpAtomic* (*render)(RpAtomic*)){
#if defined(RW_D3D9) && !defined(GTA2K_APPEARANCE_HEADLESS)
    // Original custom models show coloured triangle-edge fragments with
    // D3D9 MSAA. Keep this draw at single-sample coverage and
    // restore the caller's state so world/vehicle anti-aliasing stays enabled.
    const auto* api=Service();if(!api || !api->single_sample(api->user))return render(atomic);
    uint32 multisampling=TRUE;
    rw::d3d::getRenderState(D3DRS_MULTISAMPLEANTIALIAS,&multisampling);
    rw::d3d::setRenderState(D3DRS_MULTISAMPLEANTIALIAS,FALSE);
    render(atomic);
    rw::d3d::setRenderState(D3DRS_MULTISAMPLEANTIALIAS,multisampling);
    return atomic;
#else
    return render(atomic);
#endif
}
RpAtomic* RenderAppearance(RpAtomic* atomic){
    return RenderAppearanceWith(atomic,AtomicDefaultRenderCallBack);
}
RpAtomic* RenderTexturedAppearance(RpAtomic* atomic){
    // User BMP skins still need the native player callback to bind their atlas.
    return RenderAppearanceWith(atomic,CVisibilityPlugins::RenderPlayerCB);
}
#endif
std::string StockPath(const char* name){return std::filesystem::path(name).is_absolute()?std::string(name):std::string(CFileMgr::GetRootDirName())+name;}
bool FindStock(const char* name,gta2k_skin::Entry& entry,const char* archive="models/gta3"){
    const int file=CFileMgr::OpenFile(StockPath((std::string(archive)+".dir").c_str()).c_str(),"rb");
    if(!file)return false;
    std::uint8_t record[32];bool found=false;
    while(CFileMgr::Read(file,reinterpret_cast<const char*>(record),sizeof(record))==sizeof(record)){
        if(gta2k_skin::ArchiveEntry(record,sizeof(record),name,entry)){found=true;break;}
    }
    CFileMgr::CloseFile(file);return found;
}
bool ReadStock(const char* name,std::vector<uint8>& data,const char* archive="models/gta3"){
    gta2k_skin::Entry entry;if(!FindStock(name,entry,archive))return false;
    data.resize(entry.sectors*2048u);
    const int file=CFileMgr::OpenFile(StockPath((std::string(archive)+".img").c_str()).c_str(),"rb");
    if(!file)return false;
    const bool read=!CFileMgr::Seek(file,entry.offset*2048u,SEEK_SET)&&
        CFileMgr::Read(file,reinterpret_cast<const char*>(data.data()),data.size())==data.size();
    CFileMgr::CloseFile(file);return read;
}
struct Body {
    std::array<RwFrame*,17> frames{};
    std::array<RpAtomic*,17> atomics{};
    bool valid=true;
};
int FrameIndex(RwFrame* frame){
    for(int i=1;i<17;++i)if(gta2k_skin::SameName(GetFrameNodeName(frame),gta2k_skin::PlayerFrames[i]))return i;
    return -1;
}
RwFrame* CollectFrames(RwFrame* frame,void* data){
    auto& body=*static_cast<Body*>(data);const int i=FrameIndex(frame);
    if(i>0){if(body.frames[i])body.valid=false;body.frames[i]=frame;}
    RwFrameForAllChildren(frame,CollectFrames,data);return frame;
}
RpAtomic* CollectAtomics(RpAtomic* atomic,void* data){
    auto& body=*static_cast<Body*>(data);const int i=FrameIndex(RpAtomicGetFrame(atomic));
    if(i>0){if(body.atomics[i])body.valid=false;body.atomics[i]=atomic;}
    return atomic;
}
bool CollectBody(RpClump* clump,Body& body,bool allowEmpty=false){
    if(!clump)return false;
#ifdef PED_SKIN
    if(IsClumpSkinned(clump))return false;
#endif
    body.frames[0]=RpClumpGetFrame(clump);
    RwFrameForAllChildren(body.frames[0],CollectFrames,&body);
    RpClumpForAllAtomics(clump,CollectAtomics,&body);
    constexpr int parents[]={-1,0,1,1,1,4,5,3,7,2,9,9,9,11,13,10,15};
    for(int i=1;i<17;++i)if(!body.frames[i]||(!allowEmpty&&!body.atomics[i])||
        RwFrameGetParent(body.frames[i])!=body.frames[parents[i]]||(body.atomics[i]&&!RpAtomicGetGeometry(body.atomics[i])))return false;
    return body.valid;
}
RpClump* ReadClump(std::vector<uint8>& data){
    gta2k_skin::Chunk chunk;if(!gta2k_skin::FullPlayerClump(data.data(),uint32(data.size()),chunk))return nil;
    RwMemory memory{data.data()+chunk.start-12,chunk.end-chunk.start+12};
    auto stream=RwStreamOpen(rwSTREAMMEMORY,rwSTREAMREAD,&memory);if(!stream)return nil;
    RpClump* clump=nil;if(RwStreamFindChunk(stream,rwID_CLUMP,nil,nil))clump=RpClumpStreamRead(stream);
    RwStreamClose(stream,nil);return clump;
}

bool ReadAsset(const Re3AppearanceAsset& asset,std::vector<uint8>& data){
    if(asset.kind==RE3_APPEARANCE_ARCHIVE)return ReadStock(asset.entry,data,asset.path);
    if(asset.kind!=RE3_APPEARANCE_FILE || !CollectionModMenu::AppearanceFileEnabled(asset.path))return false;
    const int file=CFileMgr::OpenFile(asset.path,"rb");if(!file)return false;
    std::array<char,4096> buffer{};data.clear();size_t n;
    try {while((n=CFileMgr::Read(file,buffer.data(),buffer.size()))!=0){
        if(data.size()+n>16*1024*1024){CFileMgr::CloseFile(file);return false;}
        data.insert(data.end(),buffer.data(),buffer.data()+n);
    }}catch(...){CFileMgr::CloseFile(file);throw;}
    CFileMgr::CloseFile(file);return !data.empty();
}
uint32_t Present(void*,const Re3AppearanceAsset* asset) try {
    if(!asset)return 0;
    if(asset->kind==RE3_APPEARANCE_FILE){if(!CollectionModMenu::AppearanceFileEnabled(asset->path))return 0;std::error_code error;if(!std::filesystem::is_regular_file(asset->path,error))return 0;if(!asset->rigid)return 1;}
    else if(asset->kind==RE3_APPEARANCE_ARCHIVE){gta2k_skin::Entry entry;if(!FindStock(asset->entry,entry,asset->path))return 0;if(!asset->rigid)return 1;}
    else return 0;
    std::vector<uint8> bytes;gta2k_skin::Chunk selected;return ReadAsset(*asset,bytes)&&gta2k_skin::FullPlayerClump(bytes.data(),uint32(bytes.size()),selected);
}catch(...){return 0;}
const Re3AppearanceHost resources{sizeof(resources),nullptr,Present};
RwTexDictionary* ReadDictionary(std::vector<uint8>& data){
    RwMemory memory{data.data(),uint32(data.size())};auto* stream=RwStreamOpen(rwSTREAMMEMORY,rwSTREAMREAD,&memory);if(!stream)return nil;
    RwTexDictionary* result=nil;if(RwStreamFindChunk(stream,rwID_TEXDICTIONARY,nil,nil))result=RwTexDictionaryGtaStreamRead(stream);RwStreamClose(stream,nil);return result;
}
RwTexDictionary* ReadAssetDictionary(const Re3AppearanceAsset& asset){std::vector<uint8> bytes;return ReadAsset(asset,bytes)?ReadDictionary(bytes):nil;}
RpClump* ReadPair(const Re3AppearanceAsset& model,const Re3AppearanceAsset& textures,RwTexture* atlas=nullptr){
    std::vector<uint8> bytes;if(!ReadAsset(model,bytes))return nil;
    auto* dictionary=textures.kind?ReadAssetDictionary(textures):nil;if(textures.kind&&!dictionary)return nil;
    auto* previous=RwTexDictionaryGetCurrent();if(dictionary)RwTexDictionarySetCurrent(dictionary);
#if defined(RW_D3D11) && !defined(GTA2K_APPEARANCE_HEADLESS)
    struct AtlasScope {
        rw::Texture* previous;
        ~AtlasScope(){rw::ExchangeStreamAtlas(previous);}
    } scope{rw::ExchangeStreamAtlas(atlas)};
#endif
    RpClump* clump=nil;
    if(model.rigid)clump=ReadClump(bytes);
    else{RwMemory memory{bytes.data(),uint32(bytes.size())};auto* stream=RwStreamOpen(rwSTREAMMEMORY,rwSTREAMREAD,&memory);
        if(stream){if(RwStreamFindChunk(stream,rwID_CLUMP,nil,nil))clump=RpClumpStreamRead(stream);RwStreamClose(stream,nil);}}
    RwTexDictionarySetCurrent(previous);if(dictionary)RwTexDictionaryDestroy(dictionary);return clump;
}
RpGeometry* AlphaTorsoWithoutOriginalNeck(RpGeometry* src){
    // The pinned v2 torso contains a separate 19-vertex/22-face flesh neck.
    // The donor head already includes its own neck down into the collar.
    // Validate that isolated component before making a private index buffer;
    // the original asset, clothing, vertex attributes and material stay intact.
    if(!src || src->numVertices<=0 || src->numVertices>20000 || src->numTriangles<=0 || src->numTriangles>60000 || src->numMorphTargets!=1 ||
        src->numTexCoordSets!=1 || !src->triangles || !src->texCoords[0] ||
        !src->morphTargets[0].vertices || RpSkinGeometryGetSkin(src))return nullptr;
    const auto* api=SelectionService();if(!api)return nullptr;
    std::vector<Re3AppearanceVertex> copied(src->numVertices);std::vector<Re3AppearanceTriangle> faces(src->numTriangles);std::vector<uint16_t> indices(src->numTriangles);
    for(int i=0;i<src->numVertices;++i){const auto& p=src->morphTargets[0].vertices[i];const auto& uv=src->texCoords[0][i];copied[i]={p.x,p.y,p.z,uv.u,uv.v};}
    for(int i=0;i<src->numTriangles;++i){const auto& t=src->triangles[i];faces[i]={t.v[0],t.v[1],t.v[2],t.matId};}
    const auto count=api->neck_faces(api->user,copied.data(),uint32(copied.size()),faces.data(),uint32(faces.size()),indices.data(),uint32(indices.size()));
    if(!count || count>indices.size())return nullptr;
    std::vector<rw::Triangle> kept;kept.reserve(count);for(uint32_t i=0;i<count;++i){if(indices[i]>=src->numTriangles)return nullptr;kept.push_back(src->triangles[indices[i]]);}
    const auto flags=(src->flags&~rw::Geometry::NATIVEINSTANCE)|(src->numTexCoordSets<<16);
    auto* dst=rw::Geometry::create(src->numVertices,int(kept.size()),flags);if(!dst)return nullptr;
    const auto vertices=src->numVertices;
    memcpy(dst->morphTargets[0].vertices,src->morphTargets[0].vertices,vertices*sizeof(rw::V3d));
    if(src->morphTargets[0].normals)memcpy(dst->morphTargets[0].normals,src->morphTargets[0].normals,vertices*sizeof(rw::V3d));
    if(src->colors)memcpy(dst->colors,src->colors,vertices*sizeof(rw::RGBA));
    memcpy(dst->texCoords[0],src->texCoords[0],vertices*sizeof(rw::TexCoords));
    memcpy(dst->triangles,kept.data(),kept.size()*sizeof(rw::Triangle));
    for(int i=0;i<src->matList.numMaterials;++i)if(dst->matList.appendMaterial(src->matList.materials[i])<0){dst->destroy();return nullptr;}
    dst->morphTargets[0].boundingSphere=src->morphTargets[0].boundingSphere;dst->unlock();
    return dst;
}
bool ApplyHead(RpClump* target,const Re3AppearancePlan& plan){
    // Borrow the exact rigid head geometry and its own materials. The target
    // keeps its body/collar and hierarchy, omitting only the old torso neck.
    auto* donor=ReadPair(plan.head_model,plan.head_textures);
    if(!donor)return false;
    const std::unique_ptr<RpClump,void(*)(RpClump*)> donorOwner(donor,[](RpClump* value){RpClumpDestroy(value);});
    Body body,source;
    bool valid=CollectBody(target,body)&&CollectBody(donor,source);
    auto* geometry=valid?RpAtomicGetGeometry(source.atomics[12]):nullptr;
    valid=valid && geometry && geometry->matList.numMaterials>0;
    if(valid)RpGeometryForAllMaterials(geometry,[](RpMaterial* material,void* data){
        auto* texture=RpMaterialGetTexture(material);
        if(!texture||!RwTextureGetRaster(texture))*static_cast<bool*>(data)=false;
        return material;
    },&valid);
    RpGeometry* torso=nullptr;
    if(valid){
        torso=AlphaTorsoWithoutOriginalNeck(RpAtomicGetGeometry(body.atomics[9]));
    }
    valid=valid && torso;
    if(valid){
        RpAtomicSetGeometry(body.atomics[9],torso,0);
        RpAtomicSetGeometry(body.atomics[12],geometry,0);
    }
    if(torso)torso->destroy();
    // setGeometry retains its own reference, including the material textures.
    return valid;
}
bool ShotgunMaterial(RpGeometry* geometry,int index){
    if(!geometry||index<0||index>=geometry->matList.numMaterials)return false;
    auto* texture=RpMaterialGetTexture(geometry->matList.materials[index]);
    const auto* api=Service();return texture && api && api->weapon_material(api->user,RwTextureGetName(texture));
}
// Only private, freshly read geometries are modified. Skin weights, vertices,
// UVs and the source DFF remain intact; rebuild meshes after filtering faces.
void FilterShotgun(RpGeometry* geometry,bool keep){
    if(!geometry)return;
    geometry->lock(rw::Geometry::LOCKPOLYGONS);int count=0;
    for(int i=0;i<geometry->numTriangles;++i){const auto triangle=geometry->triangles[i];
        if(ShotgunMaterial(geometry,triangle.matId)==keep)geometry->triangles[count++]=triangle;
    }
    geometry->numTriangles=count;geometry->unlock();
}
RpAtomic* RenderOpeningShotgun(RpAtomic* atomic){
    auto* clump=RpAtomicGetClump(atomic);
    if(IsClumpSkinned(clump)){
        auto* hierarchy=GetAnimHierarchyFromSkinClump(clump);
        const int index=hierarchy?RpHAnimIDGetIndex(hierarchy,BONE_Rhand):-1;
        if(index<0)return atomic;
        RwMatrix inverse;rw::Matrix::invert(&inverse,RwFrameGetLTM(RpClumpGetFrame(clump)));
        auto* frame=RpAtomicGetFrame(atomic);
        rw::Matrix::mult(RwFrameGetMatrix(frame),&RpHAnimHierarchyGetMatrixArray(hierarchy)[index],&inverse);
        RwMatrixUpdate(RwFrameGetMatrix(frame));RwFrameUpdateObjects(frame);
    }
    return AtomicDefaultRenderCallBack(atomic);
}
bool PrepareRig(RpClump* clump,bool allowEmpty=false){
#ifdef PED_SKIN
    if(IsClumpSkinned(clump)){
        auto hierarchy=GetAnimHierarchyFromClump(clump);if(!hierarchy)return false;
        auto skin=RpSkinGeometryGetSkin(RpAtomicGetGeometry(IsClumpSkinned(clump)));
        if(!skin||RpSkinGetNumBones(skin)!=hierarchy->numNodes)return false;
        // FillFrameArraySkin indexes directly; reject missing bones first.
        for(int i=PED_MID;i<PED_NODE_MAX;++i){
            const int index=RpHAnimIDGetIndex(hierarchy,ConvertPedNode2BoneTag(i));
            if(index<0||index>=hierarchy->numNodes)return false;
        }
        RpClumpForAllAtomics(clump,[](RpAtomic* atomic,void* data){
            if(RpSkinGeometryGetSkin(RpAtomicGetGeometry(atomic)))RpSkinAtomicSetHAnimHierarchy(atomic,static_cast<RpHAnimHierarchy*>(data));
            return atomic;
        },hierarchy);
        if(!hierarchy->interpolator->currentAnim)
            RpHAnimHierarchySetCurrentAnim(hierarchy,HAnimAnimationCreateForHierarchy(hierarchy));
        if(!hierarchy->interpolator->currentAnim)return false;
        RpHAnimHierarchySetFlags(hierarchy,(RpHAnimHierarchyFlag)(rpHANIMHIERARCHYUPDATEMODELLINGMATRICES|rpHANIMHIERARCHYUPDATELTMS));
        Re3CharacterHeadBindPose(clump);
        return true;
    }
#endif
    Body body;if(!CollectBody(clump,body,allowEmpty))return false;
    for(int i=1;i<17;++i){
        CVisibilityPlugins::SetFrameHierarchyId(body.frames[i],0);
        for(auto assoc=CPedModelInfo::m_pPedIds;assoc->name;++assoc)
            if(gta2k_skin::SameName(GetFrameNodeName(body.frames[i]),assoc->name))
                CVisibilityPlugins::SetFrameHierarchyId(body.frames[i],assoc->hierId);
    }
    return true;
}
}
namespace {
RwTexture* Bitmap(const char* file,const char* skin){
    auto* image=RtBMPImageRead(file);if(!image)return nil;
    int32 width,height,depth,format;RwImageFindRasterFormat(image,rwRASTERTYPETEXTURE,&width,&height,&depth,&format);
    auto* raster=RwRasterCreate(width,height,depth,format);if(!raster){RwImageDestroy(image);return nil;}
    RwRasterSetFromImage(raster,image);RwImageDestroy(image);auto* texture=RwTextureCreate(raster);if(!texture){RwRasterDestroy(raster);return nil;}
    RwTextureSetName(texture,skin);RwTextureSetFilterMode(texture,rwFILTERLINEAR);return texture;
}
RwTexture* PlanTexture(const Re3AppearancePlan& plan,const char* logical){
    if(plan.bitmap)return CollectionModMenu::AppearanceFileEnabled(plan.skin_texture.path) ? Bitmap(plan.skin_texture.path,logical) : nil;
    auto* dictionary=ReadAssetDictionary(plan.skin_texture);if(!dictionary)return nil;
    auto* texture=RwTexDictionaryFindNamedTexture(dictionary,plan.texture);
    if(!texture&&*plan.texture_fallback)texture=RwTexDictionaryFindNamedTexture(dictionary,plan.texture_fallback);
    if(texture){texture->addRef();RwTextureSetName(texture,logical);RwTextureSetFilterMode(texture,rwFILTERLINEAR);}
    RwTexDictionaryDestroy(dictionary);return texture;
}
RpClump* CreatePlan(const Re3AppearancePlan& plan,bool preview){
    const auto releaseTexture=[](RwTexture* value){RwTextureDestroy(value);};
    std::unique_ptr<RwTexture,decltype(releaseTexture)> atlas(nullptr,releaseTexture);
#if defined(RW_D3D11) && !defined(GTA2K_APPEARANCE_HEADLESS)
    // Bitmap outfits supply one atlas for every material. Resolve it before
    // streaming the clump so its original names never bind to an unrelated TXD.
    if (*plan.key && !plan.model_textures.kind && (plan.flags & RE3_APPEARANCE_UNIFORM_TEXTURE)) {
        atlas.reset(CPlayerSkin::GetSkinTexture(plan.key));
        if(!atlas)return nil;
    }
#endif
    auto* clump=ReadPair(plan.model,plan.model_textures,atlas.get());if(!clump)return nil;
    std::unique_ptr<RpClump,void(*)(RpClump*)> owner(clump,Re3AppearanceDestroy);
    if(plan.flags&RE3_APPEARANCE_VALIDATE_TEXTURES){bool valid=true;
        RpClumpForAllAtomics(clump,[](RpAtomic* atomic,void* data){RpGeometryForAllMaterials(RpAtomicGetGeometry(atomic),[](RpMaterial* material,void* data){auto* texture=RpMaterialGetTexture(material);if(!texture||!RwTextureGetRaster(texture)||RwRasterGetWidth(RwTextureGetRaster(texture))<=0)*static_cast<bool*>(data)=false;return material;},data);return atomic;},&valid);
        if(!valid)return nil;}
    if(plan.flags&RE3_APPEARANCE_REMOVE_GUN)RpClumpForAllAtomics(clump,[](RpAtomic* atomic,void*){FilterShotgun(RpAtomicGetGeometry(atomic),false);return atomic;},nil);
    if(*plan.root_name){auto* name=GetFrameNodeName(RpClumpGetFrame(clump));if(!name)return nil;strncpy(name,plan.root_name,23);name[23]=0;}
    if(!PrepareRig(clump,(plan.flags&RE3_APPEARANCE_EMPTY_LIMBS)!=0))return nil;
    if(preview&&(plan.flags&RE3_APPEARANCE_GAZE))Re3PreviewSetGaze(clump,plan.gaze_pitch);
    if(*plan.key){
        if(!atlas)atlas.reset(CPlayerSkin::GetSkinTexture(plan.key));
        auto* texture=atlas.get();if(!texture)return nil;
        struct Context{RwTexture* texture;const char* match;};Context context{texture,plan.flags&RE3_APPEARANCE_NAMED_TEXTURE?plan.replace_texture:nullptr};
        if(plan.flags&(RE3_APPEARANCE_UNIFORM_TEXTURE|RE3_APPEARANCE_NAMED_TEXTURE))RpClumpForAllAtomics(clump,[](RpAtomic* atomic,void* data){RpGeometryForAllMaterials(RpAtomicGetGeometry(atomic),[](RpMaterial* material,void* data){auto& context=*static_cast<Context*>(data);auto* old=RpMaterialGetTexture(material);if(!context.match||(old&&gta2k_skin::SameName(old->name,context.match)))RpMaterialSetTexture(material,context.texture);return material;},data);return atomic;},&context);
    }
    if(plan.flags&RE3_APPEARANCE_ALPHA_HEAD)ApplyHead(clump,plan);
    auto* info=static_cast<CPedModelInfo*>(CModelInfo::GetModelInfo(MI_PLAYER));
    if(info)CVisibilityPlugins::SetClumpModelInfo(clump,info);else CVisibilityPlugins::SetFrameHierarchyId(RpClumpGetFrame(clump),0);
    RpClumpForAllAtomics(clump,CClumpModelInfo::SetAtomicRendererCB,(plan.flags&RE3_APPEARANCE_NATIVE_TEXTURE)?(void*)RenderTexturedAppearance:(void*)RenderAppearance);
    if(preview)RwFrameUpdateObjects(RpClumpGetFrame(clump));return owner.release();
}
bool Plan(const char* skin,bool preview,Re3AppearancePlan& plan){
    const auto* api=SelectionService();
    plan={};
    plan.size=sizeof(plan);
    if(!api || !skin)return false;
#ifdef COLLECTION_SHARED_APPEARANCES
    // Stock Claude stays the default in profiles without a campaign override.
    if(!Service() && !strcmp(skin,DEFAULT_SKIN_NAME))
        for(const auto& row:ModData::Rows("outfits"))
            if(row.size()==2 && row[0]=="stock-key" && row[1].size()<32 && !row[1].compare(0,2,"$$")){
                skin=row[1].c_str();break;
            }
#endif
    return api->plan(api->user,&resources,skin,preview,&plan);
}
bool ScenePlan(uint32_t operation,const char* model,const char* skin,Re3AppearancePlan& plan){const auto* api=Service();plan={};plan.size=sizeof(plan);return api&&api->scene(api->user,&resources,operation,model,CCutsceneMgr::GetCutsceneName(),skin,&plan);}
}
bool Re3AppearanceActive(){return SelectionService()!=nullptr;}
bool Re3AppearanceBuiltin(const char* skin){const auto* api=SelectionService();return api&&api->builtin(api->user,skin);}
bool Re3AppearanceAvailable(const char* skin){const auto* api=SelectionService();if(!api || !api->available(api->user,&resources,skin))return false;
#ifdef COLLECTION_SHARED_APPEARANCES
    if(!Service() && strcmp(skin,DEFAULT_SKIN_NAME)){
        Re3AppearancePlan plan{};
        if(!Plan(skin,false,plan))return false;
        // Only installed mod assets add extra choices to a stock game's list.
        if(plan.model.kind!=RE3_APPEARANCE_FILE && plan.skin_texture.kind!=RE3_APPEARANCE_FILE)return false;
        for(const auto& row:ModData::Rows("outfits"))
            if(row.size()==2 && row[0]=="stock-key" && !strcmp(skin,row[1].c_str()))return false;
    }
#endif
    return true;}
bool Re3AppearanceSelectable(const char* skin){Re3AppearanceChoice choice{};return !Re3AppearanceDescribe(skin,choice)||choice.selectable!=0;}
bool Re3AppearanceReadChoice(unsigned index,Re3AppearanceChoice& choice){const auto* api=SelectionService();choice.size=sizeof(choice);return api&&api->choice(api->user,index,&choice);}
bool Re3AppearanceDescribe(const char* key,Re3AppearanceChoice& choice){const auto* api=SelectionService();choice.size=sizeof(choice);return api&&api->describe(api->user,key,&choice);}
RwTexture* Re3AppearanceLoadTexture(const char* skin) try {Re3AppearancePlan plan{};return Plan(skin,false,plan)?PlanTexture(plan,skin):nil;}catch(...){return nil;}
#include "CollectionBetaPlayer.inc"
RpClump* Re3AppearanceCreate(const char* skin,bool preview) try {
    if(CollectionFeatures::BetaPlayer() && skin && !strcmp(skin,DEFAULT_SKIN_NAME))
        return CollectionBetaPlayerClump(preview);
    Re3AppearancePlan plan{};return Plan(skin,preview,plan)?CreatePlan(plan,preview):nil;}catch(...){return nil;}
RpClump* Re3AppearanceDefaultActor(const char* model) try {Re3AppearancePlan plan{};return ScenePlan(RE3_APPEARANCE_DEFAULT_ACTOR,model,nullptr,plan)?CreatePlan(plan,false):nil;}catch(...){return nil;}
RpClump* Re3AppearanceCutscenePlayer(uint32 id) try {
    auto* model=CModelInfo::GetModelInfo(id);if(!model)return nil;Re3AppearancePlan plan{};
    const auto* skin=CWorld::Players[CWorld::PlayerInFocus].m_aSkinName;
    RpClump* clump=nil;
    if(CollectionFeatures::SessionPolicy("ScriptedBodies"))clump=StoryActor(skin,model->GetModelName());
    else if(ScenePlan(RE3_APPEARANCE_SCENE_PLAYER,CollectionFeatures::PlayerOutfit(model->GetModelName()),skin,plan))clump=CreatePlan(plan,false);
    if(clump){CVisibilityPlugins::SetClumpModelInfo(clump,static_cast<CClumpModelInfo*>(model));RpClumpForAllAtomics(clump,CClumpModelInfo::SetAtomicRendererCB,(void*)RenderAppearance);}return clump;
}catch(...){return nil;}
void Re3AppearanceDestroy(RpClump* clump){
    if(!clump)return;
    Re3PreviewStop(clump);
#ifdef PED_SKIN
    // Same ownership rule as CEntity::DeleteRwObject; the skin interpolator
    // doesn't destroy its current animation when the frame hierarchy goes away.
    RpClumpForAllAtomics(clump,[](RpAtomic* atomic,void*){
        auto hierarchy=RpSkinAtomicGetHAnimHierarchy(atomic);
        if(RpSkinGeometryGetSkin(RpAtomicGetGeometry(atomic))&&hierarchy&&hierarchy->interpolator->currentAnim){
            RpHAnimAnimationDestroy(hierarchy->interpolator->currentAnim);hierarchy->interpolator->currentAnim=nil;
        }
        return atomic;
    },nil);
#endif
    RpClumpDestroy(clump);
}
bool Re3AppearanceSetPlayer(CPed* ped,const char* skin){
    if(!SelectionService())return true;
    if(!ped||!ped->GetClump()||ped->GetModelIndex()!=MI_PLAYER)return false;
    auto replacement=CollectionFeatures::SessionPolicy("ScriptedBodies") ? StoryActor(skin,CModelInfo::GetModelInfo(MI_PLAYER)->GetModelName()) : Re3AppearanceCreate(skin,false);if(!replacement)return false;
    auto original=ped->GetClump();
    auto oldData=*RPANIMBLENDCLUMPDATA(original);
    AnimBlendFrameData* frames[PED_NODE_MAX]{};
    if(oldData){
        RpAnimBlendClumpInit(replacement);
        RpAnimBlendClumpFillFrameArray(replacement,frames);
        for(int i=PED_MID;i<PED_NODE_MAX;++i)if(!frames[i]){Re3AppearanceDestroy(replacement);return false;}
    }
    const CMatrix world(ped->GetMatrix());
    const int weapon=oldData?ped->m_wepModelID:-1;
    std::vector<CAnimBlendAssociation*> animations;
    if(oldData){
        for(auto link=oldData->link.next;link;link=link->next)animations.push_back(CAnimBlendAssociation::FromLink(link));
        // Keep association object identities, including callback arguments and
        // vehicle-animation pointers. Only their frame/node bindings change.
        for(auto animation:animations){animation->link.Remove();animation->BindToClump(replacement);}
        auto newData=*RPANIMBLENDCLUMPDATA(replacement);
        for(auto i=animations.rbegin();i!=animations.rend();++i)newData->link.Prepend(&(*i)->link);
        newData->velocity2d=&ped->m_vecAnimMoveDelta;
        ped->RemoveWeaponModel(-1);
    }
    ped->DeleteRwObject();
    ped->AttachToRwObject((RwObject*)replacement);
    ped->GetMatrix()=world;
    if(oldData){
        for(int i=0;i<PED_NODE_MAX;++i)ped->m_pFrames[i]=frames[i];
        if(weapon!=-1)ped->AddWeaponModel(weapon);
    }
    RwFrameUpdateObjects(RpClumpGetFrame(replacement));
    return true;
}


RpClump* Re3AppearanceOpeningAccomplice(uint32 id) try {
    auto* model=CModelInfo::GetModelInfo(id);if(!model)return nil;Re3AppearancePlan plan{};
    if(!ScenePlan(RE3_APPEARANCE_ACCOMPLICE,model->GetModelName(),nullptr,plan))return nil;
    auto* clump=CreatePlan(plan,false);if(clump)CVisibilityPlugins::SetClumpModelInfo(clump,static_cast<CClumpModelInfo*>(model));return clump;
}catch(...){return nil;}
bool Re3AppearancePreserveMistyNeck(RpAtomic* atomic,uint32 id) try {
    auto* model=CModelInfo::GetModelInfo(id);
    if(!atomic || !model || !gta2k_skin::SameName(model->GetModelName(),"misty"))return false;
    auto* src=RpAtomicGetGeometry(atomic);
    // Match only the supplied Alpha Misty head, never another Misty variant.
    if(!src || src->numVertices!=195 || src->numTriangles!=276 || src->numMorphTargets!=1 ||
       src->numTexCoordSets!=1 || !src->triangles || !src->texCoords[0] || !src->morphTargets[0].vertices ||
       RpSkinGeometryGetSkin(src) || src->matList.numMaterials!=1)return false;
    auto* texture=RpMaterialGetTexture(src->matList.materials[0]);
    if(!texture || !gta2k_skin::SameName(RwTextureGetName(texture),"Misty_top"))return false;
    const auto* points=src->morphTargets[0].vertices;std::vector<rw::Triangle> kept;
    for(int i=0;i<src->numTriangles;++i){const auto& t=src->triangles[i];
        if(t.v[0]>=195 || t.v[1]>=195 || t.v[2]>=195)return false;
        if(points[t.v[0]].x<-.09f || points[t.v[1]].x<-.09f || points[t.v[2]].x<-.09f)kept.push_back(t);
    }
    if(kept.size()!=14)return false;
    const auto flags=(src->flags&~rw::Geometry::NATIVEINSTANCE)|(src->numTexCoordSets<<16);
    auto* neck=rw::Geometry::create(src->numVertices,int(kept.size()),flags);if(!neck)return false;
    const auto count=src->numVertices;
    memcpy(neck->morphTargets[0].vertices,points,count*sizeof(rw::V3d));
    if(src->morphTargets[0].normals)memcpy(neck->morphTargets[0].normals,src->morphTargets[0].normals,count*sizeof(rw::V3d));
    if(src->colors)memcpy(neck->colors,src->colors,count*sizeof(rw::RGBA));
    memcpy(neck->texCoords[0],src->texCoords[0],count*sizeof(rw::TexCoords));
    memcpy(neck->triangles,kept.data(),kept.size()*sizeof(rw::Triangle));
    if(neck->matList.appendMaterial(src->matList.materials[0])<0){neck->destroy();return false;}
    neck->morphTargets[0].boundingSphere=src->morphTargets[0].boundingSphere;neck->unlock();
    RpAtomicSetGeometry(atomic,neck,0);neck->destroy();return true;
}catch(...){return false;}

bool Re3AppearanceOpeningWeapon(RpClump* target,uint32 modelId) try {
    auto* model=CModelInfo::GetModelInfo(modelId);
    if(!target||!model)return false;Re3AppearancePlan plan{};
    if(!ScenePlan(RE3_APPEARANCE_SCENE_WEAPON,model->GetModelName(),nullptr,plan))return false;
    auto* source=ReadPair(plan.model,plan.model_textures);if(!source)return false;
    // A donor can supply its complete animated hand as well as the weapon.
    bool transferHand=false;
    for(const auto& r:ModData::Rows("outfits"))
        if(r.size()==8 && r[0]=="scene" && r[1]=="weapon" && r[7]=="hand" &&
           gta2k_skin::SameName(CCutsceneMgr::GetCutsceneName(),r[2].c_str()) &&
           gta2k_skin::SameName(model->GetModelName(),r[3].c_str())){transferHand=true;break;}
    if(transferHand && !IsClumpSkinned(target)){
        struct Hand { RpAtomic* atomic=nullptr;unsigned count=0; } donor,recipient;
        auto find=[](RpAtomic* atomic,void* data)->RpAtomic*{
            auto& hand=*static_cast<Hand*>(data);
            if(gta2k_skin::SameName(GetFrameNodeName(RpAtomicGetFrame(atomic)),"SRhand")){hand.atomic=atomic;++hand.count;}
            return atomic;
        };
        RpClumpForAllAtomics(source,find,&donor);RpClumpForAllAtomics(target,find,&recipient);
        bool rifle=false;
        if(donor.count==1 && recipient.count==1){auto* geometry=RpAtomicGetGeometry(donor.atomic);
            if(geometry)for(int i=0;i<geometry->numTriangles;++i)rifle|=ShotgunMaterial(geometry,geometry->triangles[i].matId);
            if(rifle){RpAtomicSetGeometry(recipient.atomic,geometry,0);RpClumpDestroy(source);return true;}
        }
        RpClumpDestroy(source);return false;
    }
    RpAtomic* gun=nil;
    RpClumpForAllAtomics(source,[](RpAtomic* atomic,void* result){
        auto* geometry=RpAtomicGetGeometry(atomic);bool found=false;
        for(int i=0;i<geometry->numTriangles;++i)found|=ShotgunMaterial(geometry,geometry->triangles[i].matId);
        if(found){FilterShotgun(geometry,true);*static_cast<RpAtomic**>(result)=RpAtomicClone(atomic);}return atomic;
    },&gun);
    if(gun){
        auto* parent=RpClumpGetFrame(target);
        if(!IsClumpSkinned(target)){
            auto* hand=RpAnimBlendClumpFindFrame(target,"SRhand");
            if(!hand){RpAtomicDestroy(gun);RpClumpDestroy(source);return false;}
            parent=hand->frame;
        }
        auto* frame=RwFrameCreate();strcpy(GetFrameNodeName(frame),"gta2k_bet_shotgun");
        RpAtomicSetFrame(gun,frame);RwFrameAddChild(parent,frame);
        RpAtomicSetRenderCallBack(gun,RenderOpeningShotgun);
        RpClumpAddAtomic(target,gun);
    }
    RpClumpDestroy(source);return gun!=nil;
}catch(...){return false;}

void Re3AppearanceAlignBankPistol(CCutsceneObject& prop)
{
    if(!CCutsceneMgr::IsRunning() || prop.GetModelIndex()!=MI_CUTOBJ04 || !prop.m_rwObject)return;
    auto* clump=prop.GetClump();
    const auto* animation=RpAnimBlendClumpGetFirstAssociation(clump);
    if(!animation || !animation->hierarchy)return;
    const auto* name=animation->hierarchy->name;
    const OutfitRow* gripRule=nullptr;
    RwV3d offset{};
    for(const auto& r:ModData::Rows("outfits"))
        if(r.size()==10 && r[0]=="grip" && gta2k_skin::SameName(CCutsceneMgr::GetCutsceneName(),r[1].c_str()) &&
           gta2k_skin::SameName(name,r[2].c_str()) && (r[6]=="left" || r[6]=="right") &&
           SafeOutfitStem(r[3]) && SafeOutfitStem(r[4]) && SafeOutfitStem(r[5]) &&
           ModData::Number(r[7],offset.x) && ModData::Number(r[8],offset.y) && ModData::Number(r[9],offset.z) &&
           std::abs(offset.x)<=2.f && std::abs(offset.y)<=2.f && std::abs(offset.z)<=2.f){gripRule=&r;break;}
    if(!gripRule)return;
    const auto& rule=*gripRule;
    const bool right=rule[6]=="right";
    auto* gun=RpAnimBlendClumpFindFrame(clump,rule[3].c_str());
    if(!gun || !gun->frame)return;
    auto* parent=RwFrameGetParent(gun->frame);
    if(!parent)return;

    for(int i=0;i<NUMCUTSCENEOBJECTS;++i){
        auto* actor=CCutsceneMgr::GetCutsceneObject(i);
        if(!actor || !actor->gta2kSelectedPlayerSkin || !actor->m_rwObject)continue;
        auto* model=CModelInfo::GetModelInfo(actor->GetModelIndex());
        if(!model || !gta2k_skin::SameName(model->GetModelName(),rule[4].c_str()))continue;
        auto* hand=RpAnimBlendClumpFindFrame(actor->GetClump(),rule[5].c_str());
        if(!hand || !hand->frame)return;

        // Preserve the mirrored hand-local grip from compose_bank_animation.py.
        RwMatrix grip, world, inverse;
        RwMatrixSetIdentity(&grip);
        grip.right={0,right?-1.f:1.f,0};
        grip.up={1,0,0};
        grip.at={0,0,right?1.f:-1.f};
        grip.pos=offset;
        RwMatrixUpdate(&grip);
        rw::Matrix::mult(&world,&grip,RwFrameGetLTM(hand->frame));
        RwMatrixInvert(&inverse,RwFrameGetLTM(parent));
        rw::Matrix::mult(RwFrameGetMatrix(gun->frame),&world,&inverse);
        RwMatrixUpdate(RwFrameGetMatrix(gun->frame));
        RwFrameUpdateObjects(gun->frame);
        return;
    }
}

// Operates on the scene instance, never the streaming model or gameplay ped.
bool Re3AppearanceOpeningHead(RpClump* target,uint32 id) try {
    auto* model=CModelInfo::GetModelInfo(id);Re3AppearancePlan plan{};
    if(!target||!model||!ScenePlan(RE3_APPEARANCE_SCENE_HEAD,model->GetModelName(),nullptr,plan))return false;
    // Rigid classic cutscene bodies have one separately owned Shead atomic.
    // Fail closed for an incompatible custom/skinned body rather than damage it.
    if(IsClumpSkinned(target))return false;
    auto* source=ReadPair(plan.head_model,plan.head_textures);if(!source)return false;
    std::unique_ptr<RpClump,void(*)(RpClump*)> owner(source,[](RpClump* p){RpClumpDestroy(p);});
    auto find=[](RpClump* clump){
        struct Search{RpAtomic* atomic=nullptr;unsigned count=0;} found;
        RpClumpForAllAtomics(clump,[](RpAtomic* a,void* data){
            auto& f=*static_cast<Search*>(data);
            if(gta2k_skin::SameName(GetFrameNodeName(RpAtomicGetFrame(a)),"Shead")){f.atomic=a;++f.count;}
            return a;
        },&found);
        return found.count==1?found.atomic:nullptr;
    };
    auto* old=find(target);auto* donor=find(source);
    if(!old||!donor)return false;
    auto* geometry=RpAtomicGetGeometry(donor);if(!geometry)return false;
    bool valid=true;
    RpGeometryForAllMaterials(geometry,[](RpMaterial* m,void* data){
        auto* t=RpMaterialGetTexture(m);if(!t||!RwTextureGetRaster(t))*static_cast<bool*>(data)=false;return m;
    },&valid);
    if(!valid)return false;
    // setGeometry retains geometry/materials; keep target frame, body and rig.
    RpAtomicSetGeometry(old,geometry,0);
    RpAtomicSetRenderCallBack(old,RenderAppearance);
    return true;
}catch(...){return false;}
