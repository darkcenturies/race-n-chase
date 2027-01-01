#include "common.h"
#include "CollectionShadows.h"
#include "RncPlugin.h"
#include "ShadowService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "DistanceControls.h"
#include "Entity.h"
#include "Pools.h"
#include "PlayerPed.h"
#include "Camera.h"
#include "Timer.h"
#include "Timecycle.h"
#include "Shadows.h"
#include "ColModel.h"
#include "World.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <vector>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3ShadowService* Service(){
#ifndef RNC_UNIFIED
 if(CollectionShadows::Active()) {
    static const auto start=RncPlugin::resolve<const Re3ShadowService*(*)()>("ProjectedShadows","Start");
    if(start)return start();
 }
#endif
 const auto* api=Re3GetModApi(1);if(!api || !api->service)return nullptr;
 const auto* c=static_cast<const Re3CampaignService*>(api->service("gta2k-campaign",1));
 if(!c || c->size<RE3_CAMPAIGN_BYTES_THROUGH(shadows) || !c->shadows)return nullptr;
 const auto* s=c->shadows;return s->size>=sizeof(*s) && s->version==1?s:nullptr;
}
bool playerCaster=false;
constexpr int states[]={rw::TEXTUREFILTER,rw::TEXTUREADDRESSU,rw::TEXTUREADDRESSV,rw::CULLMODE,rw::ALPHATESTFUNC,rw::ALPHATESTREF};
std::map<uint64_t,RwTexture*> textures;uint64_t nextTexture=0,nextRevision=0;
struct Identity {uint64_t entity=0,revision=0;RwObject* object=nullptr;int model=-1;};
std::map<uint64_t,Identity> identities;
Re3ShadowPoint Point(CVector v){return {v.x,v.y,v.z};}
uint64_t Entity(CEntity* entity){if(entity->IsPed() && CPools::GetPedPool())return (uint64_t(1)<<32)|uint32_t(CPools::GetPedRef(static_cast<CPed*>(entity)));if(entity->IsVehicle() && CPools::GetVehiclePool())return (uint64_t(2)<<32)|uint32_t(CPools::GetVehicleRef(static_cast<CVehicle*>(entity)));return 0;}
CEntity* Resolve(uint64_t id){const auto kind=id>>32;const auto handle=int32_t(id);if(handle<0)return nullptr;if(kind==1 && CPools::GetPedPool())return CPools::GetPed(handle);if(kind==2 && CPools::GetVehiclePool())return CPools::GetVehicle(handle);return nullptr;}
uint64_t Revision(CEntity* entity,uint64_t id){
 // Bound records by pool slot. Pointer identity stays within the engine.
 auto& slot=identities[(id&0xffffffff00000000ull)|(uint32_t(id)>>8)];
 if(slot.entity!=id || slot.object!=entity->m_rwObject || slot.model!=entity->GetModelIndex())slot={id,++nextRevision,entity->m_rwObject,entity->GetModelIndex()};return slot.revision;
}
struct MeshContext {Re3ShadowMeshVisitor visit;void* user;std::vector<Re3ShadowPoint> points;std::vector<Re3ShadowTriangle> triangles;uint32_t visited=0;};
RpAtomic* Atomic(RpAtomic* atomic,void* data){
 auto& out=*static_cast<MeshContext*>(data);auto* geometry=atomic->geometry;
 if(!(atomic->object.object.flags&rpATOMICRENDER) || !geometry || !atomic->getFrame() || !geometry->triangles || !geometry->morphTargets || !geometry->morphTargets[0].vertices || geometry->numVertices<=0 || geometry->numVertices>50000 || geometry->numTriangles<=0 || geometry->numTriangles>40000)return atomic;
 auto* frame=atomic->getFrame()->getLTM();auto* skin=rw::Skin::get(geometry);auto* hierarchy=rw::Skin::getHierarchy(atomic);std::array<rw::Matrix,128> bones;
 const bool skinned=skin && hierarchy && hierarchy->matrices && skin->inverseMatrices && skin->weights && skin->indices && skin->numBones>0 && skin->numBones<=128 && skin->numBones<=hierarchy->numNodes;
 if(skinned)for(int i=0;i<skin->numBones;++i){auto inverse=reinterpret_cast<rw::Matrix*>(skin->inverseMatrices)[i];inverse.flags=0;rw::Matrix::mult(&bones[i],&inverse,&hierarchy->matrices[i]);if(hierarchy->flags&rw::HAnimHierarchy::LOCALSPACEMATRICES){auto local=bones[i];rw::Matrix::mult(&bones[i],&local,frame);}}
 out.points.resize(geometry->numVertices);out.triangles.resize(geometry->numTriangles);
 for(int i=0;i<geometry->numVertices;++i){const auto vertex=geometry->morphTargets[0].vertices[i];rw::V3d world{};
  if(skinned){for(int j=0;j<4;++j){const int bone=skin->indices[i*4+j];const float weight=skin->weights[i*4+j];if(weight<=0 || bone>=skin->numBones)continue;rw::V3d v;rw::V3d::transformPoints(&v,&vertex,1,&bones[bone]);world.x+=v.x*weight;world.y+=v.y*weight;world.z+=v.z*weight;}}
  else rw::V3d::transformPoints(&world,&vertex,1,frame);out.points[i]={world.x,world.y,world.z};
 }
 for(int i=0;i<geometry->numTriangles;++i){const auto& t=geometry->triangles[i];out.triangles[i]={t.v[0],t.v[1],t.v[2]};}
 const Re3ShadowMesh mesh{sizeof(mesh),uint32_t(out.points.size()),uint32_t(out.triangles.size()),out.points.data(),out.triangles.data()};out.visit(out.user,&mesh);++out.visited;return atomic;
}
uint32_t Geometry(void*,uint64_t id,uint64_t revision,Re3ShadowMeshVisitor visit,void* user){
 auto* entity=Resolve(id);if(!entity || !entity->m_rwObject || !visit)return 0;
 try{if(Revision(entity,id)!=revision)return 0;MeshContext context{visit,user};if(RwObjectGetType(entity->m_rwObject)==rpCLUMP)RpClumpForAllAtomics(entity->GetClump(),Atomic,&context);else if(RwObjectGetType(entity->m_rwObject)==rpATOMIC)Atomic(entity->GetAtomic(),&context);return context.visited?1:0;}catch(...){return 0;}
}
void Close(void*,uint64_t id){const auto found=textures.find(id);if(found==textures.end())return;RwTextureDestroy(found->second);textures.erase(found);}
uint64_t Upload(void*,uint64_t id,const uint8_t* pixels,uint32_t resolution,uint32_t stride){
 if(!pixels || !resolution || resolution>512 || stride<resolution*4 || stride>4096)return 0;
 auto* image=RwImageCreate(resolution,resolution,32);if(!image)return 0;if(!RwImageAllocatePixels(image)){RwImageDestroy(image);return 0;}
 for(uint32_t y=0;y<resolution;++y)memcpy(image->pixels+y*image->stride,pixels+y*stride,resolution*4);
 const auto found=textures.find(id);RwTexture* texture=found==textures.end()?nullptr:found->second;const bool reusable=texture && uint32_t(RwRasterGetWidth(texture->raster))==resolution;
 if(!reusable){int w,h,d,f;RwImageFindRasterFormat(image,rwRASTERTYPETEXTURE,&w,&h,&d,&f);auto* raster=RwRasterCreate(w,h,d,f);texture=raster?RwTextureCreate(raster):nullptr;if(raster && !texture)RwRasterDestroy(raster);}
 const bool okay=texture && RwRasterSetFromImage(texture->raster,image);RwImageDestroy(image);if(!okay){if(!reusable && texture)RwTextureDestroy(texture);return 0;}
 RwTextureSetFilterMode(texture,rwFILTERLINEAR);RwTextureSetAddressing(texture,rwTEXTUREADDRESSCLAMP);
 if(reusable)return id;
 try{const auto next=++nextTexture;textures.emplace(next,texture);Close(nullptr,id);return next;}catch(...){RwTextureDestroy(texture);return 0;}
}
uint32_t Store(void*,const Re3ShadowDraw* draw){
 if(!draw || draw->size<sizeof(*draw) || !std::isfinite(draw->position.x+draw->position.y+draw->position.z+draw->radius+draw->draw_distance) || draw->radius<=0 || draw->draw_distance<=0)return 0;
 const auto found=textures.find(draw->texture);if(found==textures.end())return 0;const bool previous=playerCaster;playerCaster=draw->player!=0;
 CVector position{draw->position.x,draw->position.y,draw->position.z};const auto count=CShadows::ShadowsStoredToBeRendered;
 CShadows::StoreShadowToBeRendered(SHADOWTYPE_DARK,found->second,&position,0,draw->radius,draw->radius,0,int16((std::min)(draw->strength,255u)),0,0,0,draw->draw_distance,false,1);
 playerCaster=previous;return CShadows::ShadowsStoredToBeRendered!=count?1:0;
}
float Distance(void*,float value){return Gta2kShadowDistance(value);}
const Re3ShadowHost host{sizeof(host),1,nullptr,Geometry,Upload,Close,Store,Distance};
}
Gta2kShadowCasterScope::Gta2kShadowCasterScope(CEntity* caster):previous(playerCaster){playerCaster=caster && caster==FindPlayerPed();}
Gta2kShadowCasterScope::~Gta2kShadowCasterScope(){playerCaster=previous;}
Gta2kShadowTextureScope::Gta2kShadowTextureScope(const void* texture):active(false){for(const auto& entry:textures)if(entry.second==texture){active=true;break;}if(!active)return;for(unsigned i=0;i<6;++i)previous[i]=rw::GetRenderState(states[i]);rw::SetRenderState(rw::TEXTUREFILTER,rwFILTERLINEAR);rw::SetRenderState(rw::TEXTUREADDRESSU,rwTEXTUREADDRESSCLAMP);rw::SetRenderState(rw::TEXTUREADDRESSV,rwTEXTUREADDRESSCLAMP);rw::SetRenderState(rw::CULLMODE,rw::CULLNONE);rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAALWAYS);rw::SetRenderState(rw::ALPHATESTREF,0);}
Gta2kShadowTextureScope::~Gta2kShadowTextureScope(){if(active)for(unsigned i=0;i<6;++i)rw::SetRenderState(states[i],previous[i]);}
int Gta2kShadowQueueLimit(int capacity){
 if(CollectionShadows::Active() && !CollectionShadows::PixelEnabled())return (std::min)(capacity,48);
 const auto* s=Service();return s && s->queue_limit?int((std::min)(uint32_t((std::max)(0,capacity)),s->queue_limit(s->user,uint32_t((std::max)(0,capacity)),playerCaster))):(std::min)(capacity,48);}
int Re3ShadowMode(){const auto* s=Service();return s && s->mode?s->mode(s->user):1;}
unsigned Re3ShadowBudget(){const auto* s=Service();return s && s->budget?s->budget(s->user):48;}
bool Re3ShadowSetMode(int value){const auto* s=Service();return s && s->set_mode && s->set_mode(s->user,value)!=0;}
bool Re3ShadowSetBudget(float value){const auto* s=Service();return s && s->set_budget && s->set_budget(s->user,value)!=0;}
bool Gta2kStoreDynamicShadow(CEntity* entity,bool pedestrian){
 if(CollectionShadows::Active() && !CollectionShadows::PixelEnabled())return false;
 const auto* s=Service();if(!s || !s->store || !entity || !entity->m_rwObject || !entity->GetColModel())return false;try{const auto id=Entity(entity);if(!id)return false;const auto& box=entity->GetColModel()->boundingBox;const Re3ShadowFacts facts{sizeof(facts),CTimer::GetFrameCounter(),CTimer::GetTimeInMilliseconds(),entity==FindPlayerPed()?1u:0u,pedestrian?1u:0u,entity->bIsVisible?1u:0u,uint32_t(CTimeCycle::GetShadowStrength()),entity->GetModelIndex(),id,Revision(entity,id),Point(entity->GetPosition()),Point(box.min),Point(box.max),Point(CTimeCycle::GetSunDirection()),Point(TheCamera.GetPosition())};return s->store(s->user,&host,&facts)!=0;}catch(...){return false;}}
void Gta2kDynamicShadowsShutdown(){CShadows::ShadowsStoredToBeRendered=0;const auto* s=Service();if(s && s->release)s->release(s->user,&host);for(auto& entry:textures)RwTextureDestroy(entry.second);textures.clear();identities.clear();playerCaster=false;}
