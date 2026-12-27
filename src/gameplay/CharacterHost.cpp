// Optional authored folder convention; no meshes or textures are embedded.
#include "CharacterHost.h"
#include "CollectionModMenu.h"
#include "CharacterService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "modloader.h"
#include <filesystem>
#include <cstring>
#include <vector>
#include "VisibilityPlugins.h"
#include "RwHelper.h"
#include <string>
#include "NodeName.h"
#include "CutsceneMgr.h"
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
bool cloningCutsceneBody=false,cloningCutsceneHead=false;
const Re3CharacterService* Service(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(characters) || !campaign->characters)return nullptr;
    const auto* api=campaign->characters;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
uint32_t Lookup(void*,uint32_t kind,const char* name,char* out,uint32_t capacity) try {
    if(!name || !out || !capacity)return 0;
    std::string path=name;
#ifdef MODLOADER
    if(kind==RE3_CHARACTER_MODEL)path=ModLoader_RegisterAndGetClumpFile_Unsafe(name);
    else if(kind==RE3_CHARACTER_TEXTURE)path=ModLoader_RegisterAndGetTexDiction_Unsafe(name);
#endif
    if(path==name){
        const auto* host=Re3GetModApi(1);
        const auto* campaign=host?static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1)):nullptr;
        if(campaign && campaign->size>=RE3_CAMPAIGN_BYTES_THROUGH(resolve) && campaign->resolve){
            const auto* resolved=campaign->resolve(campaign->user,name);if(resolved)path=resolved;
        }
    }
    std::error_code error;
    if(!CollectionModMenu::AppearanceFileEnabled(std::filesystem::absolute(path.empty() ? "." : path).string().c_str()) || path.empty() || path.size()>=capacity || !std::filesystem::is_regular_file(path,error))return 0;
    std::memcpy(out,path.c_str(),path.size()+1);return 1;
}catch(...){return 0;}
const Re3CharacterResourceHost resources{sizeof(resources),nullptr,Lookup};
}

Re3CharacterCloneScope::Re3CharacterCloneScope(bool head) : previousBody(cloningCutsceneBody), previousHead(cloningCutsceneHead) {
    cloningCutsceneBody = !head; cloningCutsceneHead = head;
}
Re3CharacterCloneScope::~Re3CharacterCloneScope() { cloningCutsceneBody = previousBody; cloningCutsceneHead = previousHead; }

// An optional embedded head remains visible until a script attaches its facial
// head. Silent actors and non-dialogue scenes need no extra scripted entity.
void Re3CharacterEmbeddedHead(RpClump *clump, bool visible)
{
    const auto* api=Service();if(!clump || !api)return;
    struct Context{const Re3CharacterService* api;bool visible;};Context context{api,visible};
    RpClumpForAllAtomics(clump, [](RpAtomic *atomic, void *data) {
        const auto& context=*static_cast<const Context*>(data);
        if (context.api->embedded_head(context.api->user,GetFrameNodeName(RpAtomicGetFrame(atomic)))) {
            auto flags = RpAtomicGetFlags(atomic);
            RpAtomicSetFlags(atomic, context.visible ? flags | rpATOMICRENDER : flags & ~rpATOMICRENDER);
        }
        return atomic;
    }, &context);
}

void Re3CharacterModelTextures(RpClump *clump, const char *name)
{
    if (!clump || !IsClumpSkinned(clump) || !name || !*name) return;
    const auto* api=Service();if(!api)return;
    Re3CharacterPair pair{};pair.size=sizeof(pair);
    if(!api->pair(api->user,&resources,RE3_CHARACTER_TEXTURES,name,&pair))return;
    RwStream *stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, pair.textures);
    if (!stream) return;
    RwTexDictionary *dictionary = nil;
    if (RwStreamFindChunk(stream, rwID_TEXDICTIONARY, nil, nil)) dictionary = RwTexDictionaryGtaStreamRead(stream);
    RwStreamClose(stream, nil);
    if (!dictionary) return;
    // Special-model slots can still resolve a material through the stock
    // generic dictionary. Bind matching names directly from the active TXD.
    RpClumpForAllAtomics(clump, [](RpAtomic *atomic, void *data) {
        RpGeometryForAllMaterials(RpAtomicGetGeometry(atomic), [](RpMaterial *material, void *data) {
            RwTexture *current = RpMaterialGetTexture(material);
            if (current) {
                RwTexture *replacement = RwTexDictionaryFindNamedTexture(static_cast<RwTexDictionary*>(data), current->name);
                if (replacement) RpMaterialSetTexture(material, replacement);
            }
            return material;
        }, data);
        return atomic;
    }, dictionary);
    RwTexDictionaryDestroy(dictionary);
}

// A missing facial clip must keep the authored bind pose, rather than collapse
// facial helpers and discard the head's attachment-cancelling rotation.
void Re3CharacterHeadBindPose(RpClump *clump) try
{
    const auto* api=Service();if(!clump || !api)return;
    auto *hierarchy = GetAnimHierarchyFromSkinClump(clump);
    if (!hierarchy) return;
    auto *animation = hierarchy->interpolator->currentAnim;
    if (!animation || animation->numFrames != hierarchy->numNodes*2) return;
    if(hierarchy->numNodes<=0 || hierarchy->numNodes>1024)return;
    hierarchy->attach();
    std::vector<Re3CharacterMatrix> matrices;std::vector<int> indexes;
    for(int i=0;i<hierarchy->numNodes;++i){auto* frame=hierarchy->nodeInfo[i].frame;if(!frame)continue;
        const auto& m=*RwFrameGetMatrix(frame);
        matrices.push_back({{m.right.x,m.right.y,m.right.z},{m.up.x,m.up.y,m.up.z},{m.at.x,m.at.y,m.at.z},{m.pos.x,m.pos.y,m.pos.z}});indexes.push_back(i);
    }
    std::vector<Re3CharacterPose> poses(matrices.size());
    if(!api->bind_pose(api->user,matrices.data(),poses.data(),uint32_t(poses.size())))return;
    for(size_t i=0;i<poses.size();++i)for(int key=0;key<2;++key){
        auto* pose=(RpHAnimStdKeyFrame*)HANIMFRAME(animation,indexes[i]+key*hierarchy->numNodes);
        const auto& p=poses[i];pose->q.imag={p.x,p.y,p.z};pose->q.real=p.w;pose->t={p.position.x,p.position.y,p.position.z};
    }
    RpHAnimHierarchySetCurrentAnim(hierarchy,animation);
    RpHAnimHierarchyUpdateMatrices(hierarchy);
}
 catch(const std::exception&){}
RpClump *Re3CharacterCloneCutscene(RpClump *original, const char *name)
{
    if (!cloningCutsceneBody && !cloningCutsceneHead) return RpClumpClone(original);
    const auto* api=Service();if(!api)return RpClumpClone(original);
    Re3CharacterPair pair{};pair.size=sizeof(pair);
    const char* logical=name;
    if(!api->pair(api->user,&resources,cloningCutsceneHead?RE3_CHARACTER_HEAD:RE3_CHARACTER_BODY,logical,&pair))return RpClumpClone(original);
    RwTexDictionary *previous = RwTexDictionaryGetCurrent();
    RwStream *stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, pair.textures);
    RwTexDictionary *dictionary = nil;
    if (stream) {
        if (RwStreamFindChunk(stream, rwID_TEXDICTIONARY, nil, nil)) dictionary = RwTexDictionaryGtaStreamRead(stream);
        RwStreamClose(stream, nil);
    }
    if (!dictionary) return RpClumpClone(original);
    RwTexDictionarySetCurrent(dictionary);
    stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, pair.model);
    RpClump *clump = nil;
    if (stream) {
        if (RwStreamFindChunk(stream, rwID_CLUMP, nil, nil)) clump = RpClumpStreamRead(stream);
        RwStreamClose(stream, nil);
    }
    RwTexDictionarySetCurrent(previous);
    RwTexDictionaryDestroy(dictionary); // Materials retain their texture references.
    if (!clump) return RpClumpClone(original);
    RpClumpForAllAtomics(clump, [](RpAtomic *atomic, void *) {
        CVisibilityPlugins::SetAtomicRenderCallback(atomic, CVisibilityPlugins::RenderPedCB);
        return atomic;
    }, nil);
    return clump;
}

std::string Re3CharacterAnimation(const char* name){
    const auto* api=Service();char result[1024]{};
    return api && api->animation(api->user,&resources,name,result,sizeof(result))?result:std::string{};
}
const Re3CharacterResourceHost* Re3CharacterResources(){return &resources;}
