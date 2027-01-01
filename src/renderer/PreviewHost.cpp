#include "common.h"
#include "PreviewHost.h"
#include "PlayerSetupHost.h"
#include "UiClipHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "MenuPresentationHost.h"
#include "RwHelper.h"
#include "RpAnimBlend.h"
#include "AnimBlendHierarchy.h"
#include "AnimBlendSequence.h"
#include "AnimBlendAssociation.h"
#include "AnimBlendClumpData.h"
#include "GripHost.h"
#include "NodeName.h"
#include "CollectionFeatures.h"
#include "Bones.h"
#include "main.h"
#include <vector>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <map>
extern CAnimBlendClumpData* gpAnimBlendClump;
void FrameUpdateCallBackNonSkinned(AnimBlendFrameData*,void*);
void FrameUpdateCallBackSkinned(AnimBlendFrameData*,void*);
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
extern const Re3AppearanceService* CollectionAppearanceService();
namespace {
const Re3AppearanceService* Service(){
    if(const auto* api=::CollectionAppearanceService())return api;
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(appearances) || !campaign->appearances)return nullptr;
    const auto* api=campaign->appearances;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
Re3CharacterMatrix Copy(const RwMatrix& m){return {{m.right.x,m.right.y,m.right.z},{m.up.x,m.up.y,m.up.z},{m.at.x,m.at.y,m.at.z},{m.pos.x,m.pos.y,m.pos.z}};}
RwMatrix Copy(const Re3CharacterMatrix& m){RwMatrix result;RwMatrixSetIdentity(&result);result.right={m.right.x,m.right.y,m.right.z};result.up={m.up.x,m.up.y,m.up.z};result.at={m.at.x,m.at.y,m.at.z};result.pos={m.position.x,m.position.y,m.position.z};RwMatrixUpdate(&result);return result;}
uint32_t Begin(void* user,uint32_t count) try {
    if(!count||count>128)return 0;auto& animation=*static_cast<CAnimBlendHierarchy*>(user);
    auto* sequences=new CAnimBlendSequence[count];animation.sequences=sequences;animation.numSequences=int(count);return 1;
}catch(...){return 0;}
uint32_t Track(void* user,uint32_t index,const char* name,const Re3PreviewKey* keys,uint32_t count) try {
    auto& animation=*static_cast<CAnimBlendHierarchy*>(user);if(index>=uint32_t(animation.numSequences)||!name||!keys||!count||count>65535)return 0;
    auto& sequence=animation.sequences[index];sequence.SetName(const_cast<char*>(name));sequence.SetNumFrames(int(count),false);float previous=0;
    for(uint32_t i=0;i<count;++i){auto* key=sequence.GetKeyFrame(int(i));const auto& source=keys[i];key->rotation=CQuaternion(source.x,source.y,source.z,source.w);key->deltaTime=source.time-previous;previous=source.time;}
    return 1;
}catch(...){return 0;}

struct Preview {
    Re3PreviewBounds bounds;
    CAnimBlendHierarchy animation;
    std::unique_ptr<CAnimBlendAssociation> association;
    int head=-1;
    RwMatrix headInModel;
    float time=0;
    ~Preview(){association.reset();animation.Shutdown();}
};
std::map<RpClump*,std::unique_ptr<Preview>> previews;
std::map<RpClump*,float> previewGaze;
Re3PreviewBounds MeasurePreview(RpClump* clump){
    Re3PreviewBounds bounds{1e10f,-1e10f,0};
    RwFrameUpdateObjects(RpClumpGetFrame(clump));
    struct Context {Re3PreviewBounds* bounds;RpHAnimHierarchy* hierarchy;}
        context{&bounds,IsClumpSkinned(clump)?GetAnimHierarchyFromSkinClump(clump):nullptr};
    RpClumpForAllAtomics(clump,[](RpAtomic* atomic,void* data){
        auto& context=*static_cast<Context*>(data);auto& bounds=*context.bounds;
        auto geometry=RpAtomicGetGeometry(atomic);if(!geometry)return atomic;
        auto vertices=RpMorphTargetGetVertices(RpGeometryGetMorphTarget(geometry,0));
        auto skin=RpSkinGeometryGetSkin(geometry);
        std::vector<RwMatrix> palette;
        if(skin&&context.hierarchy){
            const auto inverse=RpSkinGetSkinToBoneMatrices(skin);
            palette.resize((std::min)(int(RpSkinGetNumBones(skin)),context.hierarchy->numNodes));
            for(size_t b=0;b<palette.size();++b)
                rw::Matrix::mult(&palette[b],&inverse[b],&context.hierarchy->matrices[b]);
        }
        for(int i=0;i<RpGeometryGetNumVertices(geometry);++i){
            RwV3d vertex=vertices[i];
            if(!palette.empty()){
                vertex={0,0,0};
                const auto indices=(const uint8*)RpSkinGetVertexBoneIndices(skin);
                const auto weights=(const float*)RpSkinGetVertexBoneWeights(skin);
                for(int j=0;j<4;++j){
                    const float weight=weights[i*4+j];const int bone=indices[i*4+j];
                    if(weight<=0||bone>=int(palette.size()))continue;
                    RwV3d point;RwV3dTransformPoints(&point,&vertices[i],1,&palette[bone]);
                    vertex.x+=point.x*weight;vertex.y+=point.y*weight;vertex.z+=point.z*weight;
                }
            }else RwV3dTransformPoints(&vertex,&vertex,1,RwFrameGetLTM(RpAtomicGetFrame(atomic)));
            if(!std::isfinite(vertex.x)||!std::isfinite(vertex.y)||!std::isfinite(vertex.z))continue;
            bounds.low=(std::min)(bounds.low,vertex.z);bounds.high=(std::max)(bounds.high,vertex.z);
            bounds.radius=(std::max)(bounds.radius,std::sqrt(vertex.x*vertex.x+vertex.y*vertex.y));
        }
        return atomic;
    },&context);
    return bounds.high>bounds.low&&bounds.radius>0?bounds:Re3PreviewBounds{0,1.8f,.5f};
}
}
void Re3PreviewSetGaze(RpClump* clump,float pitch){previewGaze[clump]=pitch;}
Re3PreviewBounds Re3PreviewBoundsFor(RpClump* clump){
    auto found=previews.find(clump);return found==previews.end()?Re3PreviewBounds{0,1.8f,.5f}:found->second->bounds;
}
bool Re3PreviewStart(RpClump* clump){
    const auto* api=Service();if(!api||!clump)return false;
    try{
        auto preview=std::make_unique<Preview>();auto& animation=preview->animation;
        const Re3PreviewAnimationHost host{sizeof(host),&animation,Begin,Track};if(!api->preview_animation(api->user,&host))return false;
        animation.RemoveQuaternionFlips();animation.CalcTotalTime();if(animation.totalLength<=0)return false;
        if(!RpAnimBlendClumpIsInitialized(clump))RpAnimBlendClumpInit(clump);
        preview->association=std::make_unique<CAnimBlendAssociation>();preview->association->Init(clump,&animation);
        preview->association->flags=ASSOC_REPEAT; // sample an absolute menu clock
        auto data=*RPANIMBLENDCLUMPDATA(clump);
        const bool skinned=IsClumpSkinned(clump);
        auto* hierarchy=skinned?GetAnimHierarchyFromSkinClump(clump):nullptr;
        if(hierarchy)hierarchy->attach();
        for(int i=0;i<data->numFrames;++i){
            if(skinned && !CollectionFeatures::SessionPolicy("StoryOutfits") && !CollectionFeatures::IiiDemo())data->frames[i].flag|=AnimBlendFrameData::IGNORE_TRANSLATION;
            if(!preview->association->nodes[i].sequence)data->frames[i].flag|=AnimBlendFrameData::IGNORE_ROTATION;
            auto* frame=skinned?hierarchy->nodeInfo[i].frame:data->frames[i].frame;
            const char* name=frame?GetFrameNodeName(frame):nullptr;
            if(previewGaze.count(clump) && frame && ((skinned && data->frames[i].nodeID==BONE_head) ||
                (!skinned && name && !strcmp(name,"Shead")))){
                preview->head=i;
                RwFrameUpdateObjects(RpClumpGetFrame(clump));
                RwMatrix inverse;RwMatrixInvert(&inverse,RwFrameGetLTM(RpClumpGetFrame(clump)));
                rw::Matrix::mult(&preview->headInModel,RwFrameGetLTM(frame),&inverse);
                RwV3d axis{1,0,0};RwMatrixRotate(&preview->headInModel,&axis,previewGaze.at(clump),rwCOMBINEPOSTCONCAT);
            }
        }
        previews[clump]=std::move(preview);Re3PreviewUpdate(clump,0);
        // Measure the rendered idle pose once, before the camera transform is
        // applied. Bind-pose arms and differing waist origins cannot move the floor.
        previews[clump]->bounds=MeasurePreview(clump);return true;
    }catch(const std::exception&){return false;}
}
void Re3PreviewUpdate(RpClump* clump,float seconds){
    const auto* api=Service();if(!api)return;
    auto found=previews.find(clump);if(found==previews.end())return;
    auto& preview=*found->second;
    preview.time=api->preview_step(api->user,preview.time,seconds,preview.animation.totalLength);
    preview.association->SetCurrentTime(preview.time);
    CAnimBlendNode* nodes[]{preview.association->GetNode(0),nullptr};
    AnimBlendFrameUpdateData update{};update.nodes=nodes;
    auto previous=gpAnimBlendClump;gpAnimBlendClump=*RPANIMBLENDCLUMPDATA(clump);
    gpAnimBlendClump->ForAllFrames(IsClumpSkinned(clump)?FrameUpdateCallBackSkinned:FrameUpdateCallBackNonSkinned,&update);
    gpAnimBlendClump=previous;
    // A fixed local head rotation still inherits the torso's tilt. Solve
    // against its animated parent to retain the calibrated model-space gaze.
    if(preview.head>=0){
        auto& head=(*RPANIMBLENDCLUMPDATA(clump))->frames[preview.head];
        RwMatrix parent,local,inverse,target;
        rw::Matrix::mult(&target,&preview.headInModel,RwFrameGetLTM(RpClumpGetFrame(clump)));
        if(IsClumpSkinned(clump)){
            auto* hierarchy=GetAnimHierarchyFromSkinClump(clump);RpHAnimHierarchyUpdateMatrices(hierarchy);
            RwMatrixSetIdentity(&local);const auto& q=head.hanimFrame->q;
            CQuaternion(q.imag.x,q.imag.y,q.imag.z,q.real).Get(&local);RwMatrixUpdate(&local);RwMatrixInvert(&inverse,&local);
            rw::Matrix::mult(&parent,&inverse,&hierarchy->matrices[preview.head]);
        }else{RwFrameUpdateObjects(RpClumpGetFrame(clump));parent=*RwFrameGetLTM(RwFrameGetParent(head.frame));}
        const auto copiedParent=Copy(parent),copiedTarget=Copy(target);Re3CharacterMatrix posed{};Re3CharacterPose q{};
        if(api->preview_head(api->user,&copiedParent,&copiedTarget,&posed,&q)){
            if(IsClumpSkinned(clump)){head.hanimFrame->q.imag={q.x,q.y,q.z};head.hanimFrame->q.real=q.w;}
            else{local=Copy(posed);local.pos=RwFrameGetMatrix(head.frame)->pos;*RwFrameGetMatrix(head.frame)=local;RwMatrixUpdate(RwFrameGetMatrix(head.frame));}
        }
    }
    // The standalone preview bypasses the normal animation/weapon grip path.
    Re3CharacterPreviewGrips(clump);
    RwFrameUpdateObjects(RpClumpGetFrame(clump));
    if(IsClumpSkinned(clump))RpHAnimHierarchyUpdateMatrices(GetAnimHierarchyFromSkinClump(clump));
}
void Re3PreviewStop(RpClump* clump){previews.erase(clump);previewGaze.erase(clump);}

RwV3d Re3PreviewPosition(RpClump* clump,float windowX,float windowY){
    const auto* api=Service();Re3MenuLayout layout{};layout.size=sizeof(layout);Re3CharacterVector result{};
    if(api && Re3CampaignMenuLayout(layout)){
        const Re3PreviewView view{sizeof(view),float(SCREEN_WIDTH),float(SCREEN_HEIGHT),layout.origin_x,layout.position_scale_x*640.f,windowX,windowY,Re3PreviewBoundsFor(clump),Re3PlayerSetupZoom()};
        if(api->preview_place(api->user,&view,&result))return {result.x,result.y,result.z};
    }return {1.35f,.35f,7.725f};
}
void Re3PreviewRender(RpClump* clump){
    if(!clump)return;
    if(!Re3PlayerSetupActive()){RpClumpRender(clump);return;}
    float left,top,right,bottom;
    if(!Re3PlayerSetupPreviewRect(left,top,right,bottom))return;
    const Re3UiClip clip(left,top,right,bottom);
    if(clip.Ready())RpClumpRender(clump);
}
