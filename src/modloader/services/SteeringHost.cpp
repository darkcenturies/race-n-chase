#include "SteeringHost.h"
#include "CharacterService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "AnimBlendAssociation.h"
#include "AnimBlendClumpData.h"
#include "RpAnimBlend.h"
#include "RwHelper.h"
#include "VisibilityPlugins.h"
#include "Automobile.h"
#include "Ped.h"
#include "ModelIndices.h"
#include "Bones.h"
#include <array>
#include <cmath>
#include <vector>

extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3CharacterService* Service(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(characters) || !campaign->characters)return nullptr;
    const auto* api=campaign->characters;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
Re3CharacterMatrix Copy(const RwMatrix& m){return {{m.right.x,m.right.y,m.right.z},{m.up.x,m.up.y,m.up.z},{m.at.x,m.at.y,m.at.z},{m.pos.x,m.pos.y,m.pos.z}};}
RwMatrix Copy(const Re3CharacterMatrix& m){RwMatrix result;RwMatrixSetIdentity(&result);
    result.right={m.right.x,m.right.y,m.right.z};result.up={m.up.x,m.up.y,m.up.z};result.at={m.at.x,m.at.y,m.at.z};result.pos={m.position.x,m.position.y,m.position.z};RwMatrixUpdate(&result);return result;
}
uint32_t Flags(CPed* ped){
    if(!ped)return 0;uint32_t flags=ped->IsPlayer()?RE3_STEERING_PLAYER:0;
    if(ped->Driving())flags|=RE3_STEERING_DRIVING;
    if(ped->m_pMyVehicle && ped->m_pMyVehicle->pDriver==ped)flags|=RE3_STEERING_DRIVER;
    return flags;
}
}
static RwV3d SteeringPalm(RpClump* clump,RpHAnimHierarchy* h,RwFrame* frame,int tag){
    struct Palm{RpHAnimHierarchy* h;RwFrame* frame;int tag;RwV3d total{0,0,0};int count=0;};Palm ctx{h,frame,tag};
    RpClumpForAllAtomics(clump,[](RpAtomic* a,void* raw)->RpAtomic*{
        auto& p=*static_cast<Palm*>(raw);auto* g=RpAtomicGetGeometry(a);if(!g || !RpGeometryGetMorphTarget(g,0))return a;
        const auto* vertices=RpMorphTargetGetVertices(RpGeometryGetMorphTarget(g,0));if(!vertices)return a;
        if(p.h){auto* skin=RpSkinGeometryGetSkin(g);const int hand=RpHAnimIDGetIndex(p.h,p.tag);if(!skin || hand<0 || hand>=int(RpSkinGetNumBones(skin)))return a;
            const auto* ids=(const uint8*)RpSkinGetVertexBoneIndices(skin);const auto* weights=(const float*)RpSkinGetVertexBoneWeights(skin);const auto* binds=RpSkinGetSkinToBoneMatrices(skin);
            for(int i=0;i<g->numVertices;++i){int strongest=0;for(int j=1;j<4;++j)if(weights[4*i+j]>weights[4*i+strongest])strongest=j;if(ids[4*i+strongest]!=hand || weights[4*i+strongest]<.5f)continue;
                RwV3d v;RwV3dTransformPoints(&v,&vertices[i],1,&binds[hand]);p.total.x+=v.x;p.total.y+=v.y;p.total.z+=v.z;++p.count;}
        }else if(RpAtomicGetFrame(a)==p.frame && !CVisibilityPlugins::GetAtomicModelInfo(a)){
            for(int i=0;i<g->numVertices;++i){p.total.x+=vertices[i].x;p.total.y+=vertices[i].y;p.total.z+=vertices[i].z;++p.count;}
        }return a;
    },&ctx);
    if(!ctx.count)return {0,0,0};return {ctx.total.x/ctx.count,ctx.total.y/ctx.count,ctx.total.z/ctx.count};
}

Re3SteeringPose::Re3SteeringPose(CPed* ped) {try {
    const auto* api=Service();if(!api || !ped || !ped->m_pMyVehicle)return;
    auto* car=ped->m_pMyVehicle;auto* clump=ped->GetClump();if(!clump)return;
    auto* animData=*RPANIMBLENDCLUMPDATA(clump);if(!animData)return;
    uint32_t flags=Flags(ped);
    for(auto* link=animData->link.next;link;link=link->next){auto* association=CAnimBlendAssociation::FromLink(link);
        if((association->animId==ANIM_STD_CAR_DRIVEBY_LEFT || association->animId==ANIM_STD_CAR_DRIVEBY_RIGHT) && association->blendAmount>.01f)flags|=RE3_STEERING_DRIVEBY;}
    boneCount=int(api->steering_bones(api->user,flags,car->GetModelIndex()));if(boneCount<=0 || boneCount>12)return;
    const int tags[12]={BONE_upperarmr,BONE_lowerarmr,BONE_Rhand,BONE_upperarml,BONE_lowerarml,BONE_Lhand,BONE_upperlegr,BONE_lowerlegr,BONE_footr,BONE_upperlegl,BONE_lowerlegl,BONE_footl};
    int indexes[12]{}; RwMatrix old[12],posed[12];
    hierarchy=IsClumpSkinned(clump)?GetAnimHierarchyFromSkinClump(clump):nullptr;
    if(hierarchy){
        for(int i=0;i<boneCount;++i){indexes[i]=RpHAnimIDGetIndex(hierarchy,tags[i]);if(indexes[i]<0 || indexes[i]>=hierarchy->numNodes)return;old[i]=hierarchy->matrices[indexes[i]];}
    } else {
        for(int i=0;i<boneCount;++i){auto* f=RpAnimBlendClumpFindFrame(clump,ConvertBoneTag2BoneName(tags[i]));if(!f || !f->frame)return;frames[i]=f->frame;frameSaved[i]=*RwFrameGetMatrix(frames[i]);old[i]=*RwFrameGetLTM(frames[i]);}
    }
    Re3SteeringFrame request{};request.size=sizeof(request);request.flags=flags;request.count=boneCount;request.model=car->GetModelIndex();request.angle=car->m_fSteerAngle;
    const auto& carMatrix=car->GetMatrix();
    const auto right=carMatrix.GetRight(),forward=carMatrix.GetForward(),up=carMatrix.GetUp(),position=carMatrix.GetPosition();
    request.vehicle={{right.x,right.y,right.z},{forward.x,forward.y,forward.z},{up.x,up.y,up.z},{position.x,position.y,position.z}};
    for(int i=0;i<boneCount;++i)request.bones[i]=Copy(old[i]);
    for(int side=0;side<2;++side){const int i=side*3;const auto p=SteeringPalm(clump,hierarchy,frames[i+2],tags[i+2]);request.palms[side]={p.x,p.y,p.z};}
    Re3CharacterMatrix result[12]{};
    if(api->steering_pose(api->user,&request,result,12)!=uint32_t(boneCount))return;
    for(int i=0;i<boneCount;++i)posed[i]=Copy(result[i]);
    if(hierarchy){
        const int count=hierarchy->numNodes;if(count<=0 || count>1024)return;
        saved.assign(hierarchy->matrices,hierarchy->matrices+count);touched.reserve(count);
        std::vector<int> parents(count,-1),stack(1,-1);int parent=-1;
        for(int i=0;i<count;++i){parents[i]=parent;const auto flags=hierarchy->nodeInfo[i].flags;
            if(flags & rpHANIMPUSHPARENTMATRIX)stack.push_back(parent);
            if(flags & rpHANIMPOPPARENTMATRIX){if(stack.empty())return;parent=stack.back();stack.pop_back();}else parent=i;
        }
        for(int i=0;i<count;++i){int ancestor=i,arm=-1;
            while(ancestor>=0 && arm<0){for(int j=0;j<boneCount;++j)if(ancestor==indexes[j]){arm=j;break;}if(arm<0)ancestor=parents[ancestor];}
            if(arm<0)continue;
            touched.push_back(i);RwMatrix inverse,local;RwMatrixInvert(&inverse,&old[arm]);rw::Matrix::mult(&local,&hierarchy->matrices[i],&inverse);rw::Matrix::mult(&hierarchy->matrices[i],&local,&posed[arm]);
        }
    } else {
        for(int i=0;i<boneCount;++i)if(!RwFrameGetParent(frames[i]))return;
        for(int i=0;i<boneCount;++i){auto* parent=RwFrameGetParent(frames[i]);RwMatrix inverse;RwMatrixInvert(&inverse,RwFrameGetLTM(parent));rw::Matrix::mult(RwFrameGetMatrix(frames[i]),&posed[i],&inverse);RwMatrixUpdate(RwFrameGetMatrix(frames[i]));RwFrameUpdateObjects(frames[i]);}
    }
    active=true;
} catch(const std::exception&){} }
Re3SteeringPose::~Re3SteeringPose(){
    if(!active)return;
    if(hierarchy){for(int i:touched)hierarchy->matrices[i]=saved[i];}
    else for(int i=0;i<boneCount;++i){*RwFrameGetMatrix(frames[i])=frameSaved[i];RwFrameUpdateObjects(frames[i]);}
}
bool Re3ReadSteeringWheel(CAutomobile* car, Re3SteeringMesh& mesh)
{
    const auto* api = Service();
    if (!api || !car || !car->pDriver || !car->pDriver->IsPlayer()) return false;
    mesh.size = sizeof(mesh);
    if (!api->steering_wheel(api->user, car->GetModelIndex(), car->m_fSteerAngle, &mesh) ||
        !mesh.vertex_count || mesh.vertex_count > 128 || !mesh.index_count || mesh.index_count > 512 ||
        mesh.index_count % 3) return false;
    for (uint32_t i = 0; i < mesh.vertex_count; ++i) {
        const auto& p = mesh.vertices[i].position;
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
    }
    for (uint32_t i = 0; i < mesh.index_count; ++i)
        if (mesh.indices[i] >= mesh.vertex_count) return false;
    return true;
}

void Re3SteeringWheel(CAutomobile* car){
    Re3SteeringMesh mesh{};
    if (!Re3ReadSteeringWheel(car, mesh)) return;
    RwIm3DVertex vertices[128]{};
    for (uint32_t i = 0; i < mesh.vertex_count; ++i) {
        const auto& v = mesh.vertices[i];
        const auto world = car->GetMatrix() * CVector(v.position.x,v.position.y,v.position.z);
        RwIm3DVertexSetPos(&vertices[i],world.x,world.y,world.z);
        RwIm3DVertexSetRGBA(&vertices[i],v.r,v.g,v.b,v.a);
    }
    void *texture=nullptr,*cull=nullptr;RwRenderStateGet(rwRENDERSTATETEXTURERASTER,&texture);RwRenderStateGet(rwRENDERSTATECULLMODE,&cull);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER,nullptr);RwRenderStateSet(rwRENDERSTATECULLMODE,(void*)rwCULLMODECULLNONE);
    if(RwIm3DTransform(vertices,mesh.vertex_count,nullptr,0)){RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST,mesh.indices,mesh.index_count);RwIm3DEnd();}
    RwRenderStateSet(rwRENDERSTATECULLMODE,cull);RwRenderStateSet(rwRENDERSTATETEXTURERASTER,texture);
}
void Re3SteeringSeat(CPed* ped,CVector& offset){
    const auto* api=Service();if(!api || !ped || !ped->m_pMyVehicle)return;
    Re3CharacterVector copy{offset.x,offset.y,offset.z};api->seat_offset(api->user,Flags(ped),ped->m_pMyVehicle->GetModelIndex(),&copy);
    if(std::isfinite(copy.x)&&std::isfinite(copy.y)&&std::isfinite(copy.z))offset={copy.x,copy.y,copy.z};
}
