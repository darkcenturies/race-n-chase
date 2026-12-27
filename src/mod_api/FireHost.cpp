#include "common.h"
#include "FireHost.h"
#include "IndustryHost.h"
#ifdef RW_D3D11
#include "../../vendor/librw/src/RenderImmediate.h"
#endif
#include "FireService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "MenuHost.h"
#include "ParticleMgr.h"
#include "Particle.h"
#include "ParticleObject.h"
#include "Pools.h"
#include "Object.h"
#include "General.h"
#include "Timer.h"
#include "Camera.h"
#include "Draw.h"
#include "main.h"
#include "World.h"
#include "PointLights.h"
#include "PixelHost.h"
#include "PixelService.h"
#include "PixelFire.h"
#include "PixelThermalGrid.h"
#include "Sprite.h"
#include "Shadows.h"
#include "Coronas.h"
#include "Explosion.h"
#include "Vehicle.h"
#include "ModelInfo.h"
#include "VehicleModelInfo.h"
#include "VisibilityPlugins.h"
#include "Automobile.h"
#include "Heli.h"
#include "ColModel.h"
#include "ModelIndices.h"
#include <array>
#include <map>
#include <vector>
#include <cmath>
#include <algorithm>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
uint64_t Re3MenuCopyRasterImage(RwRaster*,Re3MenuImage*);
extern RwTexture* gpFlame5Tex;
static_assert(MAX_PARTICLES==RE3_P_COUNT && NUM_EXPLOSIONS==48,"Pinned particle/explosion domain differs");
static_assert(PARTICLE_EXHAUST_FUMES==RE3_P_EXHAUST && PARTICLE_FIREBALL_SMOKE==RE3_P_FIREBALL_SMOKE && PARTICLE_HELI_DUST==RE3_P_HELI_DUST,"Pinned particle IDs differ");
namespace {
RwRaster* heatScene=nullptr;
void ReleaseHeatScene()
{
    if(heatScene)RwRasterDestroy(heatScene);
    heatScene=nullptr;
}
const Re3FireService* Service(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(fire) || !campaign->fire)return nullptr;
    const auto* api=campaign->fire;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
bool ready=false;
std::array<RwRaster**,MAX_PARTICLES> original{};
std::array<std::array<RwRaster*,20>,MAX_PARTICLES> bindings{};
std::array<uint32_t,MAX_PARTICLES> lengths{};
std::map<uint64_t,RwTexture*> textures;
uint64_t nextTexture=0;
using Profiles=std::array<Re3FireProfile,MAX_PARTICLES>;
Re3FirePoint Point(CVector p){return {p.x,p.y,p.z};}
CVector Vector(Re3FirePoint p){return {p.x,p.y,p.z};}
Re3FireProfile Copy(const tParticleSystemData& source,uint32_t type){
 Re3FireProfile out{};out.size=sizeof(out);out.type=type;
 out.Flags=source.Flags;
 out.m_fCreateRange=source.m_fCreateRange;
 out.m_fDefaultInitialRadius=source.m_fDefaultInitialRadius;
 out.m_fExpansionRate=source.m_fExpansionRate;
 out.m_fGravitationalAcceleration=source.m_fGravitationalAcceleration;
 out.m_nFrictionDecceleration=source.m_nFrictionDecceleration;
 out.m_nLifeSpan=source.m_nLifeSpan;
 out.m_nLifeSpanErrorShape=source.m_nLifeSpanErrorShape;
 out.m_nFadeToBlackTime=source.m_nFadeToBlackTime;
 out.m_nFadeToBlackAmount=source.m_nFadeToBlackAmount;
 out.m_nFadeAlphaInitialIntensity=source.m_nFadeAlphaInitialIntensity;
 out.m_nFadeAlphaTime=source.m_nFadeAlphaTime;
 out.m_nFadeAlphaAmount=source.m_nFadeAlphaAmount;
 out.m_nStartAnimationFrame=source.m_nStartAnimationFrame;
 out.m_nFinalAnimationFrame=source.m_nFinalAnimationFrame;
 out.m_nAnimationSpeed=source.m_nAnimationSpeed;
 out.m_RenderColouring={source.m_RenderColouring.red,source.m_RenderColouring.green,source.m_RenderColouring.blue,source.m_RenderColouring.alpha};return out;
}
Profiles Copy(tParticleSystemData* systems){Profiles profiles{};for(uint32_t i=0;i<MAX_PARTICLES;++i)profiles[i]=Copy(systems[i],i);return profiles;}
void Apply(tParticleSystemData* systems,const Profiles& values){for(uint32_t i=0;i<MAX_PARTICLES;++i){const auto& source=values[i];auto& out=systems[i];
 if(source.size<sizeof(source) || source.type!=i || source.m_nStartAnimationFrame<0 || source.m_nFinalAnimationFrame<source.m_nStartAnimationFrame || source.m_nFinalAnimationFrame>63)continue;
 if(!std::isfinite(source.m_fCreateRange+source.m_fDefaultInitialRadius+source.m_fExpansionRate+source.m_fGravitationalAcceleration))continue;
 out.Flags=source.Flags;
 out.m_fCreateRange=source.m_fCreateRange;
 out.m_fDefaultInitialRadius=source.m_fDefaultInitialRadius;
 out.m_fExpansionRate=source.m_fExpansionRate;
 out.m_fGravitationalAcceleration=source.m_fGravitationalAcceleration;
 out.m_nFrictionDecceleration=source.m_nFrictionDecceleration;
 out.m_nLifeSpan=source.m_nLifeSpan;
 out.m_nLifeSpanErrorShape=source.m_nLifeSpanErrorShape;
 out.m_nFadeToBlackTime=source.m_nFadeToBlackTime;
 out.m_nFadeToBlackAmount=source.m_nFadeToBlackAmount;
 out.m_nFadeAlphaInitialIntensity=source.m_nFadeAlphaInitialIntensity;
 out.m_nFadeAlphaTime=source.m_nFadeAlphaTime;
 out.m_nFadeAlphaAmount=source.m_nFadeAlphaAmount;
 out.m_nStartAnimationFrame=source.m_nStartAnimationFrame;
 out.m_nFinalAnimationFrame=source.m_nFinalAnimationFrame;
 out.m_nAnimationSpeed=source.m_nAnimationSpeed;
 out.m_RenderColouring={source.m_RenderColouring.red,source.m_RenderColouring.green,source.m_RenderColouring.blue,source.m_RenderColouring.alpha};
}}
uint64_t BuiltinImage(void*,uint32_t kind,Re3MenuImage* out){auto* texture=kind==RE3_FIRE_FLAME_IMAGE?gpFlame5Tex:kind==RE3_FIRE_SCORCH_IMAGE?gpShadowExplosionTex:nullptr;return texture?Re3MenuCopyRasterImage(texture->raster,out):0;}
uint64_t CreateTexture(void*,const uint8_t* pixels,uint32_t width,uint32_t height,uint32_t stride){
 if(!pixels || !width || !height || width>512 || height>512 || stride<width*4)return 0;
 auto* image=RwImageCreate(width,height,32);if(!image)return 0;RwImageAllocatePixels(image);if(!image->pixels){RwImageDestroy(image);return 0;}
 for(uint32_t y=0;y<height;++y)std::memcpy(image->pixels+y*image->stride,pixels+y*stride,width*4);
 int w,h,d,f;RwImageFindRasterFormat(image,rwRASTERTYPETEXTURE,&w,&h,&d,&f);auto* raster=RwRasterCreate(w,h,d,f);
 if(!raster || !RwRasterSetFromImage(raster,image)){if(raster)RwRasterDestroy(raster);RwImageDestroy(image);return 0;}RwImageDestroy(image);
 auto* texture=RwTextureCreate(raster);if(!texture){RwRasterDestroy(raster);return 0;}
 RwTextureSetFilterMode(texture,rwFILTERLINEAR);RwTextureSetAddressing(texture,rwTEXTUREADDRESSCLAMP);
 try{const auto id=++nextTexture;textures.emplace(id,texture);return id;}catch(...){RwTextureDestroy(texture);return 0;}
}
void CloseTexture(void*,uint64_t id){const auto found=textures.find(id);if(found==textures.end())return;RwTextureDestroy(found->second);textures.erase(found);}
RwTexture* Texture(uint64_t id){const auto found=textures.find(id);return found==textures.end()?nullptr:found->second;}
uint32_t Bind(void*,uint32_t type,const uint64_t* handles,uint32_t count){
 if(type>=MAX_PARTICLES || count>20 || (count && !handles))return 0;
 auto& p=mod_ParticleSystemManager.m_aParticles[type];
 if(!count){if(original[type])p.m_ppRaster=original[type];lengths[type]=0;return 1;}
 std::array<RwRaster*,20> next{};for(uint32_t i=0;i<count;++i){const auto* texture=Texture(handles[i]);if(!texture || !texture->raster)return 0;next[i]=texture->raster;}
 bindings[type]=next;p.m_ppRaster=bindings[type].data();lengths[type]=count;return 1;
}
void Clear(void*,const uint32_t* types,uint32_t count){
 if(!types || count>MAX_PARTICLES)return;
 for(auto* head:{CParticleObject::pCloseListHead,CParticleObject::pFarListHead})for(auto* object=head;object;object=object->m_pNext)object->m_pParticle=nullptr;
 for(uint32_t i=0;i<count;++i)if(types[i]<MAX_PARTICLES)CParticle::RemovePSystem(tParticleType(types[i]));
}
uint32_t Object(void*,int32_t handle,Re3FireObject* out){
 if(!out || out->size<sizeof(*out) || !CPools::GetObjectPool() || handle<0)return 0;auto* object=CPools::GetObject(handle);if(!object)return 0;
 *out={sizeof(*out),CTimer::GetTimeInMilliseconds(),object->bRenderScorched?1u:0u,object->ObjectCreatedBy==TEMP_OBJECT?1u:0u,object->GetIsStatic()?1u:0u,object->bIsVisible?1u:0u,object->bIsInWater?1u:0u,handle,Point(object->GetPosition()),Point(object->m_vecMoveSpeed)};return 1;
}
Re3FireParticle Copy(tParticleType type,const CParticle* p){return {sizeof(Re3FireParticle),uint32_t(type),Point(p->m_vecPosition),Point(p->m_vecVelocity),p->m_fSize,p->m_fExpansionRate,{p->m_Color.red,p->m_Color.green,p->m_Color.blue,p->m_Color.alpha},p->m_nAlpha,p->m_nColorIntensity,p->m_nRotation,p->m_nAnimationSpeedTimer};}
void Apply(CParticle* p,const Re3FireParticle& value){p->m_vecPosition=Vector(value.position);p->m_vecVelocity=Vector(value.velocity);p->m_fSize=value.radius;p->m_fExpansionRate=value.expansion;p->m_Color={value.colour.red,value.colour.green,value.colour.blue,value.colour.alpha};p->m_nAlpha=value.alpha;p->m_nColorIntensity=value.intensity;p->m_nRotation=value.rotation;p->m_nAnimationSpeedTimer=value.animation_timer;}
void Emit(void*,const Re3FireEmission* request){
 if(!request || request->size<sizeof(*request) || request->type>=MAX_PARTICLES || request->life>60000)return;
 const RwRGBA colour{request->colour.red,request->colour.green,request->colour.blue,request->colour.alpha};
 auto* p=request->use_colour?CParticle::AddParticle(tParticleType(request->type),Vector(request->position),Vector(request->velocity),nil,request->radius,colour,0,0,0,request->life):CParticle::AddParticle(tParticleType(request->type),Vector(request->position),Vector(request->velocity),nil,request->radius,0,0,0,request->life);
 if(p && request->exact){
  p->m_vecPosition=Vector(request->position);p->m_vecVelocity=Vector(request->velocity);p->m_fSize=request->radius;p->m_fExpansionRate=request->expansion;p->m_nAlpha=uint8((std::min)(request->alpha,255u));
 }
}
void Visit(void*,uint32_t type,Re3FireParticleVisitor visit,void* user){if(type>=MAX_PARTICLES || !visit)return;for(auto* p=mod_ParticleSystemManager.m_aParticles[type].m_pParticles;p;p=p->m_pNext){const auto value=Copy(tParticleType(type),p);visit(user,&value);}}
uint32_t Ground(void*,const Re3FirePoint* point,float* out){if(!point || !out)return 0;bool found=false;*out=CWorld::FindGroundZFor3DCoord(point->x,point->y,point->z,&found);return found?1u:0u;}
void Light(void*,const Re3FireLight* value){if(!value || value->size<sizeof(*value))return;CPointLights::AddLight(CPointLights::LIGHT_POINT,Vector(value->position),CVector(0,0,0),value->radius,value->red,value->green,value->blue,CPointLights::FOG_NONE,true);}
void Shadow(void*,const Re3FireShadow* value){
 if(!value || value->size<sizeof(*value))return;auto* texture=value->texture?Texture(value->texture):gpShadowExplosionTex;if(!texture)return;auto position=Vector(value->position);
 if(value->permanent)CShadows::AddPermanentShadow(SHADOWTYPE_DARK,texture,&position,value->front_x,value->front_y,value->side_x,value->side_y,value->intensity,value->red,value->green,value->blue,value->draw_distance,value->life,1);
 else CShadows::StoreShadowToBeRendered(SHADOWTYPE_ADDITIVE,texture,&position,value->front_x,value->front_y,value->side_x,value->side_y,value->intensity,value->red,value->green,value->blue,value->draw_distance,false,1);
}
template<class Draw>
void WithFlareState(RwRaster* selected, Draw draw)
{
 const RwRenderState states[]={rwRENDERSTATEZTESTENABLE,rwRENDERSTATEZWRITEENABLE,rwRENDERSTATEVERTEXALPHAENABLE,rwRENDERSTATESRCBLEND,rwRENDERSTATEDESTBLEND,rwRENDERSTATEFOGENABLE,rwRENDERSTATECULLMODE};
 RwUInt32 previous[7]{};for(unsigned i=0;i<7;++i)RwRenderStateGet(states[i],&previous[i]);void* raster=nullptr;RwRenderStateGet(rwRENDERSTATETEXTURERASTER,&raster);
 RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)TRUE);RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)TRUE);RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)rwBLENDONE);RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)rwBLENDONE);RwRenderStateSet(rwRENDERSTATEFOGENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATECULLMODE,(void*)rwCULLMODECULLNONE);RwRenderStateSet(rwRENDERSTATETEXTURERASTER,selected);
 draw();
 RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);for(unsigned i=0;i<7;++i)RwRenderStateSet(states[i],(void*)(uintptr)previous[i]);
}
void NativeFlareQuad(const Re3FireVertex* input)
{
 RwIm3DVertex vertices[4]{};RwImVertexIndex indices[]={0,1,2,0,2,3};
 for(int i=0;i<4;++i){const auto& v=input[i];RwIm3DVertexSetPos(&vertices[i],v.position.x,v.position.y,v.position.z);RwIm3DVertexSetU(&vertices[i],v.u);RwIm3DVertexSetV(&vertices[i],v.v);RwIm3DVertexSetRGBA(&vertices[i],v.colour.red,v.colour.green,v.colour.blue,v.colour.alpha);}
 if(RwIm3DTransform(vertices,4,nullptr,rwIM3D_VERTEXUV)){RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST,indices,6);RwIm3DEnd();}
}

#ifdef RW_D3D11
struct PublishedFlare final : rw::scene::ImmediateShape {
    std::array<Re3FireVertex,4> quad;
    rw::scene::SpriteTextureRef texture;

    void Build(rw::scene::ImmediateMesh& mesh) const override
    {
        for (const auto& v : quad)
            mesh.vertices.push_back({v.position.x,v.position.y,v.position.z,v.u,v.v,
                v.colour.red,v.colour.green,v.colour.blue,v.colour.alpha});
        mesh.indices = {0,1,2,0,2,3};
    }
};
using FlareList = std::vector<std::shared_ptr<const PublishedFlare>>;
std::shared_ptr<const FlareList> publishedFlares;
// A v1 module can call the host synchronously during its engine-thread callback.
thread_local FlareList* collectingFlares = nullptr;
void RetireFlares() { std::atomic_store(&publishedFlares,std::shared_ptr<const FlareList>{}); }
#endif

void Quad(void*,uint32_t kind,const Re3FireVertex* input)
{
    if (!input || (kind != 1 && kind != 2)) return;
    auto* texture = gpCoronaTexture[kind == 1 ? CCoronas::TYPE_STAR : CCoronas::TYPE_CIRCLE];
    if (!texture) return;
#ifdef RW_D3D11
    if (collectingFlares) {
        auto flare = std::make_shared<PublishedFlare>();
        std::copy_n(input,flare->quad.size(),flare->quad.begin());
        flare->texture = rw::d3d11::CaptureSpriteTexture(texture->raster);
        collectingFlares->push_back(std::move(flare));
        return;
    }
#endif
    WithFlareState(texture->raster,[&]{ NativeFlareQuad(input); });
}
uint32_t Random(void*){return CGeneral::GetRandomNumber();}
const Re3FireHost* Host(){static Re3FireHost host{sizeof(host),1,nullptr,nullptr,BuiltinImage,CreateTexture,CloseTexture,Bind,Clear,Object,Emit,Visit,Ground,Light,Shadow,Quad,Random};host.images=Re3MenuCanvas();return &host;}
void Update(uint32_t phase){if(const auto* api=Service())api->update(api->user,Host(),CTimer::GetTimeInMilliseconds(),CTimer::GetIsPaused()?1u:0u,phase);}
}
void Gta2kAdaptReferenceFire(tParticleSystemData* systems){if(const auto* api=Service()){auto values=Copy(systems);api->adapt(api->user,values.data(),values.size());Apply(systems,values);}}
void Gta2kInitReferenceFireRasters(tParticleSystemData* systems){
 const auto* api=Service();if(!api)return;for(uint32_t i=0;i<MAX_PARTICLES;++i)if(!lengths[i])original[i]=systems[i].m_ppRaster;
 auto values=Copy(systems);api->bind(api->user,Host(),values.data(),values.size());Apply(systems,values);ready=true;
}
void Gta2kShutdownReferenceFireRasters(){
 ReleaseHeatScene();
#ifdef RW_D3D11
 RetireFlares();
#endif
 if(const auto* api=Service())api->release(api->user);for(auto& item:textures)RwTextureDestroy(item.second);textures.clear();original.fill(nullptr);lengths.fill(0);ready=false;}
void Re3FireReloadCollectionBanks(void (*reloadTextures)()){
    if(!ready)return; // Normal world initialisation will bind these choices.
    std::array<uint32_t,MAX_PARTICLES> types{};
    for(uint32_t i=0;i<types.size();++i)types[i]=i;
    Re3IndustryForgetParticles();
    Clear(nullptr,types.data(),uint32_t(types.size()));
    Gta2kShutdownReferenceFireRasters();
    if(reloadTextures)reloadTextures();
    CParticle::ReloadConfig();
    Gta2kInitReferenceFireRasters(mod_ParticleSystemManager.m_aParticles);
}
void Re3FireBeforeReload(){for(uint32_t i=0;i<MAX_PARTICLES;++i)Bind(nullptr,i,nullptr,0);}
void Re3FireAfterReload(){if(ready)Gta2kInitReferenceFireRasters(mod_ParticleSystemManager.m_aParticles);}
int Gta2kReferenceFireRasterCount(const void* frames){for(uint32_t type=0;type<MAX_PARTICLES;++type)if(lengths[type] && frames==bindings[type].data())return lengths[type];return 0;}
pixel_fire::Source& FireSource(const CParticle&);
static std::array<pixel_fire::SmokeClaim,RE3_PIXEL_PARTICLES> smokeOwners{};
unsigned FireSlot(const CParticle&);
uint32& FireBirth(const CParticle&);
int Re3PixelRasterCount(RwRaster**);
namespace {
using pixel_fire::Source;
// The bound renderer owns particle selection. Keep the native lists and
// their expiry, intensity, size and emission positions authoritative.
enum { SustainedFlame=1, BlastFront=2, FlashFlame=3 };
void JetLights();
}

void Gta2kPrepareReferenceFireParticle(tParticleType type,CParticle* p){
    // Reset on every native pool allocation, including reuse after reload.
    smokeOwners[FireSlot(*p)]={};
    FireBirth(*p) = CTimer::GetTimeInMilliseconds();
    FireSource(*p) = type==PARTICLE_FIREBALL ? Source::Jet : type==PARTICLE_FLAME ? Source::World :
        (type==PARTICLE_GUNFLASH || type==PARTICLE_GUNFLASH_NOANIM) ? Source::Flash : Source::Open;
    if(const auto* api=Service()){auto value=Copy(type,p);api->prepare(api->user,Host(),&value);Apply(p,value);}
}
bool Gta2kReferenceFireProfile(tParticleType type){const auto* api=Service();return api && api->profile(api->user,type);}
bool Gta2kReferenceFireSolid(tParticleType type){const auto* api=Service();return api && api->solid(api->user,type);}
int Gta2kFireRenderIntensity(tParticleType type,int intensity,int alpha){const auto* api=Service();return api?api->intensity(api->user,type,intensity,alpha):intensity;}
bool Gta2kReferenceExplosionLightEnabled(){const auto* api=Service();return api && api->light_enabled(api->user);}
void Gta2kStartReferenceExplosion(unsigned id,const CVector& position,unsigned delay){
 const unsigned offset=id-unsigned((uintptr)&gaExplosion[0]);if(offset>=sizeof(gaExplosion) || offset%sizeof(CExplosion)!=2)return;
 if(const auto* api=Service()){const auto point=Point(position);api->start_explosion(api->user,Host(),offset/sizeof(CExplosion),&point,CTimer::GetTimeInMilliseconds(),delay);}
}
void Gta2kUpdateReferenceExplosionFlares(){Update(1);}
void Gta2kReferenceFlameJetLights(){Update(2); JetLights();}
void Gta2kUpdateFlyingPartTrails(){Update(0);}
bool Gta2kReferenceFireLight(const CVector& position,float strength,float flicker){const auto* api=Service();const auto point=Point(position);return api && api->fire_light(api->user,Host(),&point,strength,flicker);}
#ifdef RW_D3D11
void Gta2kPublishReferenceExplosionFlares()
{
    FlareList next;
    if (const auto* api = Service()) {
        const auto camera = Point(TheCamera.GetPosition());
        struct Collect {
            FlareList* previous;
            explicit Collect(FlareList& list) : previous(collectingFlares) { collectingFlares = &list; }
            ~Collect() { collectingFlares = previous; }
        } collecting(next);
        api->render(api->user,Host(),CTimer::GetTimeInMilliseconds(),&camera);
    }
    if (next.empty()) RetireFlares();
    else std::atomic_store(&publishedFlares,std::make_shared<const FlareList>(std::move(next)));
}

void Gta2kRenderReferenceExplosionFlares()
{
    auto view = std::atomic_load(&publishedFlares);
    if (!view) return;
    rw::Matrix identity;
    identity.setIdentity();
    for (const auto& flare : *view) {
        auto* live = rw::d3d11::LiveSpriteRaster(flare->texture);
        WithFlareState(live,[&] {
            if (!rw::d3d11::SubmitTexturedImmediateShape(flare,identity,flare->texture) && live)
                NativeFlareQuad(flare->quad.data());
        });
    }
}
#else
void Gta2kRenderReferenceExplosionFlares(){if(const auto* api=Service()){const auto camera=Point(TheCamera.GetPosition());api->render(api->user,Host(),CTimer::GetTimeInMilliseconds(),&camera);}}
#endif
void Gta2kResetReferenceExplosionFlares()
{
#ifdef RW_D3D11
    RetireFlares();
#endif
    if (const auto* api=Service()) api->reset(api->user);
}
void Gta2kResetFlyingPartTrails(){if(const auto* api=Service())api->reset(api->user);}
void Gta2kAttachFlyingPartTrail(CObject* object){if(!object || !CPools::GetObjectPool())return;if(const auto* api=Service()){Re3FireObject value{sizeof(value)};if(Object(nullptr,CPools::GetObjectRef(object),&value))api->attach(api->user,Host(),&value);}}
void Gta2kDetachFlyingPartTrail(CObject* object){if(object && CPools::GetObjectPool())if(const auto* api=Service())api->detach(api->user,CPools::GetObjectRef(object));}
void Gta2kEditionExhaustPosition(CVehicle* vehicle,CVector& position){
 const auto* api=Service();if(!api || !vehicle || !vehicle->GetColModel())return;const auto& box=vehicle->GetColModel()->boundingBox;const auto min=Point(box.min),max=Point(box.max);auto value=Point(position);
 api->exhaust_position(api->user,vehicle->GetModelIndex()==MI_DODO || vehicle->GetModelIndex()==MI_RCBANDIT?1u:0u,&min,&max,&value);position=Vector(value);
}
RwTexture* Gta2kEditionParticleTexture(const char* name,const char* mask){if(const auto* api=Service())if(auto* texture=Texture(api->particle_texture(api->user,Host(),name))){RwTextureAddRef(texture);return texture;}return RwTextureRead(name,mask);}
int Re3FireParticleStyle(){const auto* api=Service();return api?api->style(api->user):2;}
bool Re3FireSelectParticleStyle(int choice){const auto* api=Service();if(!api)return false;auto values=Copy(mod_ParticleSystemManager.m_aParticles);if(!api->select_style(api->user,Host(),choice,values.data(),values.size()))return false;Apply(mod_ParticleSystemManager.m_aParticles,values);return true;}
bool Re3FireDepthSort(){return Service()!=nullptr;}

float Re3FireExplosionCoronaSize(unsigned kind,float original){const auto* api=Service();return api?api->corona_size(api->user,kind,original):original;}
unsigned Re3FireExplosionCoronaTexture(unsigned original){const auto* api=Service();return api?api->corona_texture(api->user,original):original;}
void Re3FireWeaponBlast(int type,const CVector& position,const RwRGBA& medium,const RwRGBA& flash){
 if(type!=EXPLOSION_GRENADE && type!=EXPLOSION_ROCKET && type!=EXPLOSION_MINE)return;
 if(const auto* api=Service()){const auto point=Point(position);const Re3FireColour a{medium.red,medium.green,medium.blue,medium.alpha},b{flash.red,flash.green,flash.blue,flash.alpha};api->weapon_blast(api->user,Host(),type==EXPLOSION_MINE?1u:0u,&point,Distance(position,TheCamera.GetPosition()),&a,&b);}
}
void Re3FireVehicleLight(const CVector& position){if(const auto* api=Service()){const auto point=Point(position);api->vehicle_light(api->user,Host(),&point,CTimer::GetTimeInMilliseconds());}}

namespace {
bool PixelLights()
{
    return Re3PixelUsesSurface() && !Gta2kReferenceExplosionLightEnabled();
}

void SubmitFire(const CVector& origin, const pixel_fire::Light& light)
{
    if (light.red <= 0.f) return;
    CPointLights::AddLight(CPointLights::LIGHT_POINT, origin + CVector(0,0,light.height),
        CVector(0,0,0), light.radius, light.red, light.green, light.blue, CPointLights::FOG_NONE, false);
}

void JetLights()
{
    const auto* p = mod_ParticleSystemManager.m_aParticles[PARTICLE_FIREBALL].m_pParticles;
    if (!p || !PixelLights()) return;
    // Five native particles per shot. Coalesce neighbours so a sustained
    // stream cannot flood the actor light list or brighten with shot count.
    struct Group { CVector centre; float heat; };
    std::array<Group, 8> groups{};
    unsigned count = 0;
    for (; p; p = p->m_pNext) {
        const float heat = p->m_nColorIntensity * p->m_nAlpha / 65025.f;
        if (heat < .04f) continue;
        unsigned i = 0;
        while (i < count && (groups[i].centre - p->m_vecPosition).MagnitudeSqr() > 5.f) ++i;
        if (i == count) {
            if (count < groups.size()) groups[count++] = {p->m_vecPosition, heat};
        } else {
            groups[i].centre += (p->m_vecPosition - groups[i].centre) * .2f;
            groups[i].heat = (std::max)(groups[i].heat, heat);
        }
    }
    for (unsigned i = 0; i < count; ++i) {
        auto light = pixel_fire::Illuminate(.7f*groups[i].heat, CTimer::GetTimeInMilliseconds(), i);
        light.height = .08f;
        light.radius *= .74f;
        SubmitFire(groups[i].centre, light);
    }
}
}

bool Re3PixelFireLight(const CVector& origin, float strength, const void* emitter)
{
    if (!PixelLights() || !std::isfinite(strength) || strength <= 0.f) return false;
    SubmitFire(origin, pixel_fire::Illuminate(strength, CTimer::GetTimeInMilliseconds(),
                                            unsigned(uintptr_t(emitter) >> 3)));
    return true;
}

bool Re3PixelBlast(const CVector& origin, int type, int remaining)
{
    if (!PixelLights()) return false;
    const bool spill = type == EXPLOSION_MOLOTOV;
    const bool car = type == EXPLOSION_CAR || type == EXPLOSION_CAR_QUICK;
    const int duration = spill ? 3000 : car ? 4250 : 750;
    SubmitFire(origin, pixel_fire::Flash(duration - remaining, spill));
    return true;
}

bool Re3PixelFireParticle(CParticle* p, bool vehicle, bool pool, bool bay, bool pedestrian)
{
    if (!p) return false;
    FireSource(*p) = bay ? Source::Bay : vehicle ? Source::Engine : pool ? Source::Pool :
                     pedestrian ? Source::Pedestrian : Source::Open;
    if (pool && Re3PixelDeferFlame(PARTICLE_CARFLAME)) {
        // Spread the existing pool emissions over the ground without moving
        // the gameplay fire, changing damage, or allocating more particles.
        const float angle = (CTimer::GetTimeInMilliseconds() % 10000) * .0238761f;
        const CVector spread(.62f*std::cos(angle), .62f*std::sin(angle), .08f);
        p->m_vecPosition += spread;
        p->m_vecVelocity.z *= .32f;
        p->m_fSize *= .72f;
        return true;
    }
    return false;
}

namespace {
// Vehicle collision models do not follow the animated bonnet. Retain the
// current finite panel separately, using values only (no pooled pointers).
struct PanelFace {
    CVector a,ab,ac;
};
using FireBed=std::array<CVector,pixel_fire::Directions>;
// Follow the sheet metal, including folded damage panels. End the
// exclusion a short distance above it so gas already past the rim can
// curl back above the panel. Coordinates are relative for precision.
struct Cover {
    CVector origin;
    CVector axis[4];
    float limit[4];
    static constexpr int planes=5;
    float inside(int i,const CVector& p) const {
        if(i==4)return .085f-DotProduct(p-origin,axis[0]);
        return DotProduct(p-origin,axis[i])-limit[i];
    }
};
struct Stream {
    pixel_fire::Route path;
    CVector root,direction,escape,along;
    float weight;
};
struct Lid {
    FireBed bed;
    std::array<float,pixel_fire::Directions> clearance;
    std::vector<Stream> streams;
    CVector bay,exit,across,up,motion;
    float exposure,freeEdge;
    bool burning;
    pixel_fire::Cabin cabin;
    pixel_fire::BurnClock ignition;
    uint32 flashFrame;
    pixel_fire::Stage stage;
    std::vector<PanelFace> faces;
    CVector panelMin,panelMax;
    std::vector<Cover> covers;
    uint32 frame;
    int id;
    bool valid;
    bool emitted=false;
};
std::array<Lid,64> lids{};
const Stream& SmokePath(const Lid&,unsigned);
void RouteFire(Lid&,Re3EngineOutlet&,float span);
void RecordLid(CVehicle& car,Re3EngineOutlet& result,bool burning,float opening,
               RpGeometry* g=nullptr,RwFrame* frame=nullptr,float span=0,const FireBed* bed=nullptr,float freeEdge=1.f)
{
    const int id=CPools::GetVehicleRef(&car);
    const auto now=CTimer::GetFrameCounter();
    Lid* slot=nullptr;
    for(auto& lid:lids){
        if(lid.valid && lid.id==id){slot=&lid;break;}
        if(!lid.valid || now-lid.frame>1)slot=&lid;
    }
    if(!slot)return;
    result.guided=true;
    result.smokeSlot=int(slot-lids.data());
    const auto ms=CTimer::GetTimeInMilliseconds();
    const bool same=slot->valid && slot->id==id;
    if(!same)slot->cabin={};
    slot->ignition.update(ms,same,burning);
    const float burst=pixel_fire::Ignition(ms-slot->ignition.start);
    if(burning && burst>0 && slot->flashFrame!=now && PixelLights()){
        slot->flashFrame=now;
        SubmitFire(result.light,{.38f,5.f+burst*2.f,2.25f*burst,1.30f*burst,.54f*burst});
    }
    // CFire and the vehicle damage tick can visit the same engine.
    if(slot->valid && slot->id==id && slot->frame==now &&
       (slot->exit-result.exit).MagnitudeSqr()<.000001f){
        slot->burning|=burning;
        result.aperture=.22f+.78f*slot->exposure;
        result.smoke=SmokePath(*slot,now).escape;
        return;
    }
    slot->id=id;
    slot->frame=now;
    slot->valid=true;
    slot->burning=burning;
    if(!burning && car.IsCar()){
        const auto status=static_cast<CAutomobile&>(car).Damage.GetEngineStatus();
        using pixel_fire::Stage;
        const auto mechanical=status<ENGINE_STATUS_STEAM2 ? Stage::Steam :
                              status<ENGINE_STATUS_SMOKE ? Stage::HeavySteam :
                              status<ENGINE_STATUS_ON_FIRE ? Stage::Smoke : Stage::Soot;
        slot->stage=pixel_fire::DamageMedium(mechanical,car.m_fHealth);
    }
    slot->exposure=opening;
    slot->up=car.GetUp();
    slot->exit=result.exit;
    slot->bay=result.light;
    slot->across=car.GetRight();
    slot->motion=car.GetMoveSpeed()*50.f;
    for(int i=0;i<pixel_fire::Directions;++i)
        slot->bed[i]=bed?car.GetMatrix()*(*bed)[i]:result.exit;
    slot->freeEdge=freeEdge;
    slot->faces.clear();
    slot->covers.clear();
    if(g && frame && RpGeometryGetTriangles(g)){
        const auto* tris=RpGeometryGetTriangles(g);
        const auto* v=RpMorphTargetGetVertices(RpGeometryGetMorphTarget(g,0));
        const auto pose=car.GetMatrix()*CMatrix(RwFrameGetMatrix(frame));
        for(int i=0;i<RpGeometryGetNumTriangles(g);++i){
            const auto* k=tris[i].v;
            const auto a=pose*CVector(v[k[0]]);
            const auto ab=pose*CVector(v[k[1]])-a,ac=pose*CVector(v[k[2]])-a;
            if(slot->faces.empty())slot->panelMin=slot->panelMax=a;
            for(const auto& v:{a,a+ab,a+ac}){
                auto& lo=slot->panelMin;
                auto& hi=slot->panelMax;
                lo.x=std::min(lo.x,v.x);lo.y=std::min(lo.y,v.y);lo.z=std::min(lo.z,v.z);
                hi.x=std::max(hi.x,v.x);hi.y=std::max(hi.y,v.y);hi.z=std::max(hi.z,v.z);
            }
            slot->faces.push_back({a,ab,ac});
            auto n=CrossProduct(ab,ac);
            const float winding=DotProduct(n,slot->up);
            if(std::abs(winding)<1.e-6f)continue;
            const auto up=winding>0?slot->up:-slot->up;
            n.Normalise();
            Cover cover{a-slot->exit,{winding>0?n:-n,CrossProduct(up,ab),CrossProduct(up,ac-ab),CrossProduct(ac,up)},
                        {-.009f,0,0,0}};
            cover.limit[2]=DotProduct(ab,cover.axis[2]);
            slot->covers.push_back(cover);
        }
    }
    RouteFire(*slot,result,span);
}

// Read the engine-top material in chassis space. A local anchor survives
// door removal and animation. Cache values only, never streamed geometry.
bool EngineDeck(CVehicle& car,CVector& centre,FireBed& bed)
{
    if(!car.m_rwObject || RwObjectGetType(car.m_rwObject)!=rpCLUMP)return false;
    struct Deck { int model=-1; CVector position; float area=0; FireBed bed; };
    static std::array<Deck,128> cache{};
    auto& deck=cache[unsigned(car.GetModelIndex())%cache.size()];
    if(deck.model!=car.GetModelIndex()){
        deck.model=car.GetModelIndex();
        deck.area=0;
        RpClumpForAllAtomics(car.GetClump(),[](RpAtomic* part,void* context)->RpAtomic*{
            auto& out=*static_cast<Deck*>(context);
            auto* g=RpAtomicGetGeometry(part);
            if(!g || !RpGeometryGetTriangles(g))return part;
            for(int m=0;m<g->matList.numMaterials;++m){
                auto* tex=RpMaterialGetTexture(RpGeometryGetMaterial(g,m));
                if(!tex || strncmp(RwTextureGetName(tex),"enginetop",9))continue;
                const auto* v=RpMorphTargetGetVertices(RpGeometryGetMorphTarget(g,0));
                if(!v)continue;
                float area=0;
                CVector p(0,0,0);
                for(int i=0;i<RpGeometryGetNumTriangles(g);++i){
                    const auto& tri=RpGeometryGetTriangles(g)[i];
                    if(tri.matId!=m)continue;
                    const CVector a(v[tri.v[0]]),b(v[tri.v[1]]),c(v[tri.v[2]]);
                    const float w=CrossProduct(b-a,c-a).Magnitude();
                    p+=(a+b+c)*(w/3.f);
                    area+=w;
                }
                if(area<=out.area)continue;
                // Stratify the entire material by triangle area, including
                // the height of sloped engine decks. Cache chassis points.
                const auto local=[part](CVector point){
                    for(auto* f=RpAtomicGetFrame(part);f && RwFrameGetParent(f);f=RwFrameGetParent(f))
                        point=CMatrix(RwFrameGetMatrix(f))*point;
                    return point;
                };
                out.position=local(p*(1.f/area));
                float cumulative=0.f;
                int index=0;
                for(int i=0;i<RpGeometryGetNumTriangles(g);++i){
                    const auto& tri=RpGeometryGetTriangles(g)[i];
                    if(tri.matId!=m)continue;
                    const CVector a(v[tri.v[0]]),b(v[tri.v[1]]),c(v[tri.v[2]]);
                    cumulative+=CrossProduct(b-a,c-a).Magnitude();
                    while(index<pixel_fire::Directions &&
                          (index+.5f)*area<=cumulative*pixel_fire::Directions){
                        const auto uv=pixel_fire::TrianglePoint(index);
                        out.bed[index++]=local(a*uv.a+b*uv.b+c*uv.c)+CVector(0,0,.012f);
                    }
                }
                out.area=area;
            }
            return part;
        },&deck);
    }
    if(deck.area<=0)return false;
    centre=deck.position;
    bed=deck.bed;
    return true;
}
void PanelHit(const Lid& lid,const CVector& start,const CVector& delta,
              float& nearest,CVector& hit,CVector& normal)
{
    if(lid.faces.empty())return;
    // Most rising parcels have cleared the panel. Keep a margin for
    // rounding at city coordinates and retain the exact triangle test.
    const auto end=start+delta;
    const auto& lo=lid.panelMin;
    const auto& hi=lid.panelMax;
    auto outside=[](float a,float b,float lower,float upper){
        return std::min(a,b)>upper+.005f || std::max(a,b)<lower-.005f;
    };
    if(outside(start.z,end.z,lo.z,hi.z) || outside(start.x,end.x,lo.x,hi.x) ||
       outside(start.y,end.y,lo.y,hi.y))return;
    for(const auto& face:lid.faces){
        const auto p=CrossProduct(delta,face.ac);
        const float det=DotProduct(face.ab,p);
        if(std::abs(det)<1.e-7f)continue;
        const auto offset=start-face.a;
        const float u=DotProduct(offset,p)/det;
        if(u<0 || u>1)continue;
        const auto q=CrossProduct(offset,face.ab);
        const float v=DotProduct(delta,q)/det;
        if(v<0 || u+v>1)continue;
        const float t=DotProduct(face.ac,q)/det;
        if(t<0 || t>1 || t>=nearest)continue;
        nearest=t;
        hit=start+delta*t;
        normal=CrossProduct(face.ab,face.ac);
        normal.Normalise();
        if(det<0)normal=-normal;
    }
}

// All streams originate at the engine. A mesh query decides how far
// each one must travel before it can rise. No seam spawners or camera
// coordinates enter the solution. Smoke samples the same weighted paths.
const Stream& SmokePath(const Lid& lid,unsigned tick)
{
    float choice=float((tick*37u)%101u)/101.f;
    for(const auto& stream:lid.streams){
        choice-=stream.weight;
        if(choice<=0)return stream;
    }
    return lid.streams.back();
}
// Both stages consume one distribution. Gas rises from the deck, spreads
// under the projected underside and exits only next to clear air.
void RouteFire(Lid& lid,Re3EngineOutlet& result,float span)
{
    using namespace pixel_fire;
    const auto forward=CrossProduct(lid.up,lid.across);
    const auto xy=[&](CVector world){
        const auto d=world-lid.exit;
        return CVector(DotProduct(d,lid.across),DotProduct(d,forward),DotProduct(d,lid.up));
    };
    float left=span,right=-span,rear=span,front=-span;
    for(const auto& f:lid.faces){
        for(const auto& v:{f.a,f.a+f.ab,f.a+f.ac}){
            const auto p=xy(v);
            left=std::min(left,p.x);right=std::max(right,p.x);
            rear=std::min(rear,p.y);front=std::max(front,p.y);
        }
    }
    Underhood gas;
    const float dx=(right-left)/gas.side,dy=(front-rear)/gas.side;
    const auto centre=[&](int x,int y){
        return lid.exit+lid.across*(left+(x+.5f)*dx)+forward*(rear+(y+.5f)*dy);
    };
    const bool panel=dx>.001f && dy>.001f;
    if(panel)for(int y=0;y<gas.side;y++)for(int x=0;x<gas.side;x++){
        float t=1.001f;
        CVector hit,normal;
        PanelHit(lid,centre(x,y)-lid.up*.85f,lid.up*3.25f,t,hit,normal);
        if(t<=1.f)gas.cover(x,y,t*3.25f-.85f);
    }

    lid.streams.clear();
    float exposure=0;
    lid.clearance.fill(-1.f);
    for(int i=0;i<Directions;i++){
        const auto& root=lid.bed[i];
        const auto p=xy(root);
        if(panel && p.x>=left && p.y>=rear && p.x<right && p.y<front){
            const int x=int((p.x-left)/dx),y=int((p.y-rear)/dy);
            if(gas.feed(x,y,1.f/Directions)){
                lid.clearance[i]=std::max(0.f,gas.cells[gas.at(x,y)].z-p.z);
                exposure+=Exposure(lid.exposure,lid.clearance[i]);
                continue;
            }
        }
        const float angle=6.2831853f*(i+.5f)/Directions;
        auto direction=lid.across*p.x+forward*p.y;
        if(direction.MagnitudeSqr()<.0025f)direction=lid.across*std::cos(angle)+forward*std::sin(angle);
        else direction.Normalise();
        lid.streams.push_back({{},root,direction,root,direction,1.f/Directions});
        exposure+=1.f;
    }
    if(panel)gas.solve(dx,dy,[&](int x,int y,int face,float z,float weight){
        if(weight<1.e-7f)return;
        const auto outward=(face<2?lid.across:forward)*(face%2?1.f:-1.f);
        const auto edge=centre(x,y)+outward*(.5f*(face<2?dx:dy))+lid.up*z;
        // The visible portion inside a lifted bay connects to the closest
        // feeding patch. This interpolation does not determine the flow.
        float best=1.e10f;
        CVector root=lid.exit;
        for(int i=0;i<Directions;i++)if(lid.clearance[i]>=0){
            const float dist=(edge-lid.bed[i]).MagnitudeSqr();
            if(dist<best){best=dist;root=lid.bed[i];}
        }
        const auto delta=edge-root;
        const auto p=xy(root);
        auto along=delta-lid.up*DotProduct(delta,lid.up);
        const float run=along.Magnitude();
        if(run>.001f)along*=1.f/run;
        else along=outward;
        Route route{};
        route.covered=Route::Steps;
        route.step=run/Route::Steps;
        for(int j=0;j<Route::Steps;j++){
            const float u=float(j)/Route::Steps;
            const int a=std::clamp(int((p.x-left)/dx*(1-u)+(x+.5f)*u),0,gas.side-1);
            const int b=std::clamp(int((p.y-rear)/dy*(1-u)+(y+.5f)*u),0,gas.side-1);
            const auto& c=gas.cells[gas.at(a,b)];
            route.ceiling[j]=(c.mobility?c.z:z)-p.z-.027f;
        }
        lid.streams.push_back({route,root,outward,edge+outward*.016f+lid.up*.036f,along,weight});
    });
    lid.exposure=exposure/Directions;
    result.aperture=.22f+.78f*lid.exposure;
    result.smoke=SmokePath(lid,CTimer::GetFrameCounter()).escape;
}

bool Surface(const CVector& start,const CVector& end,CVector& hit,CVector& normal)
{
    const auto delta=end-start;
    if(delta.MagnitudeSqr()<.000001f)return false;
    float nearest=1.001f;
    auto* saved=CWorld::pIgnoreEntity;
    for(const auto& lid:lids){
        if(!lid.valid || CTimer::GetFrameCounter()-lid.frame>1)continue;
        const auto d2=(start-lid.bay).MagnitudeSqr();
        // The fixed body proxy otherwise seals the engine compartment even
        // after detachment. Keep walls, neighbouring cars and the actual lid.
        if(!saved && d2<1.21f)CWorld::pIgnoreEntity=CPools::GetVehicle(lid.id);
        if(d2>32.f+2.f*delta.MagnitudeSqr())continue;
        PanelHit(lid,start,delta,nearest,hit,normal);
    }
    CColPoint contact;
    CEntity* entity=nullptr;
    const bool found=CWorld::ProcessLineOfSight(start,end,contact,entity,true,true,false,true,true,true);
    CWorld::pIgnoreEntity=saved;
    if(found &&
       (contact.point-start).MagnitudeSqr()<nearest*nearest*delta.MagnitudeSqr()){
        hit=contact.point;
        normal=DotProduct(contact.normal,delta)>0?-contact.normal:contact.normal;
        return true;
    }
    return nearest<=1;
}
}

// Slide the visual flame along solid faces. Weapon hit detection, fire
// spread, damage timers and gameplay positions are independent of this pool.
void Re3PixelSlideFlame(CParticle& p,CVector& next)
{
    CVector hit,normal;
    if(!Surface(p.m_vecPosition,next,hit,normal))return;
    const auto rest=next-hit;
    next=hit+normal*.035f+rest-normal*DotProduct(rest,normal);
    const float impact=(std::max)(0.f,-DotProduct(p.m_vecVelocity,normal));
    const auto rise=CVector(0,0,1)-normal*normal.z;
    p.m_vecVelocity+=normal*impact+rise*(.42f*impact);
}

uint32_t Re3PixelGround(float x,float y,float z,float* height)
{
    CColPoint hit;
    CEntity* entity=nullptr;
    if(!height || !CWorld::ProcessVerticalLine(CVector(x,y,z+1.6f),z-6.f,hit,entity,
                                             true,false,false,false,true,true,nullptr) ||
       hit.normal.z<.35f)return 0;
    *height=hit.point.z;
    return 1;
}

uint32_t Re3PixelTrace(const float from[3],const float to[3],float result[6])
{
    CVector hit,n;
    if(!Surface(CVector(from[0],from[1],from[2]),CVector(to[0],to[1],to[2]),hit,n))return 0;
    result[0]=hit.x;result[1]=hit.y;result[2]=hit.z;
    result[3]=n.x;result[4]=n.y;result[5]=n.z;
    return 1;
}

CParticle* Re3PixelEngineSmoke(CParticle* particle,const Re3EngineOutlet& outlet)
{
    // Keep the native allocation, timers and fallback if the cloud pass fails.
    if(particle && outlet.guided && unsigned(outlet.smokeSlot)<lids.size()){
        FireSource(*particle)=Source::Bay;
        smokeOwners[FireSlot(*particle)]={lids[outlet.smokeSlot].id,unsigned(outlet.smokeSlot)};
    }
    return particle;
}

Re3EngineOutlet Re3PixelEngineOutlet(CVehicle* vehicle,const CVector& fallback,bool burning)
{
    Re3EngineOutlet result{fallback,fallback,1.f,false};
    if (!vehicle || !Re3PixelDeferFlame(PARTICLE_CARFLAME))
        return result;
    const auto model=vehicle->GetModelIndex();
    CVector deck(0,0,0);
    FireBed bed;
    const bool marked=EngineDeck(*vehicle,deck,bed);
    const auto exposed=[&](CVector point,const FireBed* surface=nullptr) {
        result.light=vehicle->GetMatrix()*point;
        result.exit=result.light+vehicle->GetUp()*.12f;
        result.smoke=result.exit;
        result.panel=true;
        RecordLid(*vehicle,result,burning,1.f,nullptr,nullptr,0,surface);
        return result;
    };
    if(vehicle->IsBoat()){
        // Keep CFire and CBoat on the same native engine mounts.
        if(model==MI_SPEEDER)return exposed(CVector(.4f,-2.4f,.8f));
        if(model==MI_REEFER)return exposed(CVector(2,-1,.5f));
        return exposed(CVector(-1.5f,-.5f,1.2f));
    }
    if(vehicle->IsHeli()){
        auto* hub=static_cast<CHeli*>(vehicle)->m_aHeliNodes[HELI_TOPROTOR];
        if(hub)return exposed(CVector(RwFrameGetMatrix(hub)->pos)-CVector(0,0,.4f));
    }
    if(!vehicle->IsCar())return marked?exposed(deck,&bed):result;
    auto& car=*static_cast<CAutomobile*>(vehicle);
    // Original BF Injection damage-smoke mount, shared with ignition.
    if(model==MI_BFINJECT)return exposed(CVector(.3f,-1.5f,.05f));
    if(model==MI_DODO && car.m_aCarNodes[CAR_WINDSCREEN])
        return exposed(CVector(RwFrameGetMatrix(car.m_aCarNodes[CAR_WINDSCREEN])->pos)-CVector(0,.35f,0));
    const bool rearDeck=marked && deck.y<-.3f && car.m_aCarNodes[CAR_BOOT];
    const auto door=rearDeck?DOOR_BOOT:DOOR_BONNET;
    auto* frame=car.m_aCarNodes[rearDeck?CAR_BOOT:CAR_BONNET];
    if(!frame){
        if(marked)return exposed(deck,&bed);
        // Unmarked fixed cabs have no articulating panel. Vent by the side
        // of the cab, or over the rear power pack on a coach or tank.
        const auto* col=car.GetColModel();
        if(!col)return result;
        const auto& box=col->boundingBox;
        const auto size=box.max-box.min;
        const bool rear=model==MI_COACH || model==MI_RHINO;
        const float side=DotProduct(fallback-car.GetPosition(),car.GetRight())<0?-1.f:1.f;
        const float lateral=model==MI_RCBANDIT?0.f:rear?.22f:.46f;
        return exposed(CVector(size.x*lateral*side,box.min.y+size.y*(rear?.14f:.85f),
                              box.min.z+size.z*(model==MI_RCBANDIT?.95f:.57f)));
    }
    // The local vertices remain in the closed pose even after the door matrix
    // turns. The hinge translation stays fixed when the panel flies off.
    struct Panels { RpAtomic* visible=nullptr; RpAtomic* intact=nullptr; RpAtomic* other=nullptr; } panels;
    RwFrameForAllObjects(frame, [](RwObject* obj,void* context) -> RwObject* {
        auto& found=*static_cast<Panels*>(context);
        auto* part=reinterpret_cast<RpAtomic*>(obj);
        if(RpAtomicGetFlags(part)&rpATOMICRENDER)found.visible=part;
        else found.other=part;
        if(CVisibilityPlugins::GetAtomicId(part)&ATOMIC_FLAG_OK)found.intact=part;
        return obj;
    }, &panels);
    auto* panel=panels.visible?panels.visible:panels.other;
    if (!panel) return marked?exposed(deck,&bed):result;
    auto* g = RpAtomicGetGeometry(panel);
    if (!g || RpGeometryGetNumVertices(g)<3) return result;
    auto* rest=panels.intact?RpAtomicGetGeometry(panels.intact):g;
    if(!rest || RpGeometryGetNumVertices(rest)<3)rest=g;
    const auto* v=RpMorphTargetGetVertices(RpGeometryGetMorphTarget(rest,0));
    if(!v || !RpMorphTargetGetVertices(RpGeometryGetMorphTarget(g,0)))return result;
    const CVector pivot(RwFrameGetMatrix(frame)->pos);
    float low=v[0].z;
    float left=v[0].x,right=left,rear=v[0].y,front=rear;
    for(int i=1;i<RpGeometryGetNumVertices(rest);++i){
        low=(std::min)(low,v[i].z);
        left=(std::min)(left,v[i].x); right=(std::max)(right,v[i].x);
        front=(std::max)(front,v[i].y); rear=(std::min)(rear,v[i].y);
    }
    const float width=right-left,length=front-rear;
    if(!(width>.32f && length>.24f && width<4.f && length<4.f))return result;
    const bool missing=car.Damage.GetDoorStatus(door)==DOOR_STATUS_MISSING || !panels.visible;
    const float opening=missing?1.f:std::clamp(car.Doors[door].GetAngleOpenRatio(),0.f,1.f);
    if(!marked){
        deck=pivot+CVector((left+right)*.5f,(front+rear)*.5f,low);
        // Unmarked cars use the interior of the intact panel footprint.
        // Leave fixed boat, aircraft and special vehicle mounts intact.
        for(int i=0;i<pixel_fire::Directions;++i){
            const auto u=std::fmod(.42f+i*.754877666f,1.f);
            const auto v=std::fmod(.31f+i*.569840296f,1.f);
            bed[i]=deck+CVector((u-.5f)*width*.72f,(v-.5f)*length*.64f,.012f);
        }
    }
    result.light=car.GetMatrix()*(deck+CVector(0,0,.08f));
    result.exit=car.GetMatrix()*(deck+CVector(0,0,.012f));
    result.smoke=result.exit;
    result.panel=true;
    RecordLid(car,result,burning,opening,missing?nullptr:g,frame,
              std::sqrt(width*width+length*length),&bed,std::abs(front)>std::abs(rear)?1.f:-1.f);
    return result;
}

// Register the pre-ignition plume even when the game would emit no
// steam particles. Do not consume native particle slots or change RNG.
void Re3PixelDamageVapour(CVehicle& car)
{
    if(!pixel_fire::HealthVapour(car.m_fHealth) || car.GetStatus()==STATUS_WRECKED ||
       (car.GetPosition()-TheCamera.GetPosition()).MagnitudeSqr()>90.f*90.f ||
       !Re3PixelUsesSurface())return;
    Re3PixelEngineOutlet(&car,car.GetPosition(),false);
}

bool Re3PixelSmokeType(int type)
{
    if(Re3PixelParticleKind(type)==4)return true;
    // Retain the original smoke list for older providers.
    switch (type) {
    case PARTICLE_PEDFOOT_DUST: case PARTICLE_HELI_DUST:
    case PARTICLE_CARCOLLISION_DUST: case PARTICLE_GARAGEPAINT_SPRAY:
    case PARTICLE_GUNSMOKE: case PARTICLE_GUNSMOKE2:
    case PARTICLE_SMOKE: case PARTICLE_SMOKE_SLOWMOTION:
    case PARTICLE_ENGINE_SMOKE: case PARTICLE_ENGINE_SMOKE2:
    case PARTICLE_CARFLAME_SMOKE: case PARTICLE_FIREBALL_SMOKE:
    case PARTICLE_PAINT_SMOKE: case PARTICLE_EXHAUST_FUMES:
    case PARTICLE_RUBBER_SMOKE: case PARTICLE_BURNINGRUBBER_SMOKE:
    case PARTICLE_BULLETHIT_SMOKE:
    case PARTICLE_STEAM: case PARTICLE_STEAM2:
    case PARTICLE_STEAM_NY: case PARTICLE_STEAM_NY_SLOWMOTION:
    case PARTICLE_ENGINE_STEAM: case PARTICLE_EXTINGUISH_STEAM:
        return true;
    default: return false;
    }
}

#ifdef RW_D3D9
bool Re3PixelSmoke(const Re3PixelPuff*,unsigned);
#endif

namespace {
// Fine steam detail for the late jet pass. Its cloud volume is submitted
// with all other smoke. The texture must also survive the lighting composite.
// Follow the centre-to-edge colours of the original Luigi's fog sprite.
// Apply colour to scattering mass inside the cloud shader. Separate additive
// quads would bleach overlapping volumes and show the sprite silhouette.
CVector HazeColour(float t)
{
#if __has_include("PixelHaze.inc")
    static constexpr uint8 rgba[]={
#include "PixelHaze.inc"
    };
    static_assert(sizeof(rgba)==32*32*4);
    const float x=15.f+std::clamp(t,0.f,1.f)*11.f;
    const auto sample=[](int col){
        const auto* p=rgba+4*(15*32+col);
        return CVector(float(p[0]),float(p[1]),float(p[2]))*(1.f/255.f);
    };
    const int i=int(x);
    return sample(i)+(sample(i+1)-sample(i))*(x-i);
#else
    return CVector(.46f,.34f,.65f);
#endif
}
// Only hot, live flame samples supply heat. Cold exhaust and street
// smoke use the same cloud transport even when no fire is nearby.
struct ThermalAir {
    struct Region {
        CVector origin;
        pixel_fire::ThermalGrid grid;
        uint32 last;
        bool active;
    };
    // Fixed world-space cells. Moving fires feed new cells while old
    // regions keep transporting their residual heat for two seconds.
    std::array<Region,4> regions{};
    uint32 clock=0;
    float elapsed=0;
    bool started=false;
    pixel_fire::Flow sample(const CVector& point) const {
        pixel_fire::Flow total{};
        for(const auto& r:regions){
            if(!r.active)continue;
            const auto v=point-r.origin;
            if(v.MagnitudeSqr()>48.f)continue;
            total=total+r.grid.sample(v.x,v.y,v.z,elapsed/pixel_fire::ThermalGrid::dt);
        }
        return total;
    }
    template<class Sources> void advance(const Sources& sources,uint32 now){
        using Grid=pixel_fire::ThermalGrid;
        if(!started || now-clock>500){
            for(auto& r:regions)r.active=false;
            started=true;
            elapsed=Grid::dt;
        }else elapsed+=.001f*float(now-clock);
        clock=now;
        if(elapsed<Grid::dt)return;
        // Bound catch-up after a stall. Never integrate the same tick
        // twice if weather or a second camera re-enters the particle pass.
        elapsed=std::min(elapsed,4.f*Grid::dt);
        for(auto& r:regions)if(r.active && now-r.last>2000)r.active=false;
        while(elapsed>=Grid::dt){
            elapsed-=Grid::dt;
            for(unsigned i=0;i<sources.count;++i){
                const auto& src=sources.hot[i];
                Region* target=nullptr;
                Region* spare=nullptr;
                for(auto& r:regions){
                    if(!r.active){spare=&r;continue;}
                    const auto d=src.position-r.origin;
                    if(std::abs(d.x)<2.05f && std::abs(d.y)<2.05f && d.z>-.7f && d.z<2.8f){
                        target=&r;break;
                    }
                }
                if(!target){
                    if(!spare)continue;
                    target=spare;
                    target->grid.clear();
                    target->origin=src.position;
                    target->active=true;
                }
                const auto d=src.position-target->origin;
                target->grid.fuel(d.x,d.y,d.z,std::min(1.3f,src.power));
                target->last=now;
            }
            for(auto& r:regions)if(r.active){
                CVector wind(0,0,0);
#ifdef RW_D3D9
                Re3PixelAirVelocity(&r.origin,wind);
#endif
                r.grid.step({wind.x,wind.y,wind.z,0});
            }
        }
    }
};
ThermalAir thermalAir;
struct FlameField {
    struct SourcePoint { CVector position; float power; };
    std::array<SourcePoint,96> hot;
    unsigned count=0;
    void add(CVector position,float power){
        if(power<=.01f ||
           (position-TheCamera.GetPosition()).MagnitudeSqr()>55.f*55.f)return;
        for(unsigned i=0;i<count;++i){
            // Merge only within a thermal cell. Keep hot and cold sides
            // of the same engine separate so a roll can form between them.
            if((position-hot[i].position).MagnitudeSqr()>.09f)continue;
            hot[i].power=std::max(hot[i].power,power);
            return;
        }
        if(count<hot.size())hot[count++]={position,power};
    }
    void heat(Re3PixelPuff& puff,uint32 now) const {
        struct Parcel {
            uint32 born,updated;
            pixel_fire::Heat energy;
            CVector drift{0,0,0},velocity{0,0,0};
            float spread=0;
        };
        static std::array<Parcel,RE3_PIXEL_PARTICLES+RE3_PIXEL_VAPOUR> parcels{};
        if(puff.slot>=parcels.size())return;
        auto& p=parcels[puff.slot];
        if(p.born!=puff.born_ms || now-p.updated>500)p={puff.born_ms,now,{}};
        if(now!=p.updated){
            const auto centre=CVector(puff.centre[0],puff.centre[1],puff.centre[2])+p.drift;
            float strength=0;
            const float radius=1.05f+std::min(.55f,puff.radius*.52f);
            for(unsigned i=0;i<count;++i){
                auto delta=centre-hot[i].position;
                delta.z*=delta.z>0?.76f:1.55f;
                const float weight=1.f-delta.MagnitudeSqr()/(radius*radius);
                if(weight>0)strength=std::max(strength,weight*weight*hot[i].power);
            }
            const float dt=(now-p.updated)*.001f;
            // Track thermal momentum independently of the module's ambient
            // wind and surface contacts. Sample the leading edge as well as
            // the core so a lobe rolls out as it reaches the plume cap.
            const auto mid=centre+p.velocity*(.5f*dt);
            const auto local=thermalAir.sample(mid);
            const auto cap=thermalAir.sample(mid+CVector(0,0,std::min(.65f,.62f*puff.radius)));
            const CVector shear(cap.x-local.x,cap.y-local.y,cap.z-local.z);
            p.energy.advance(std::max(.58f*strength,local.heat),dt);
            const auto flow=CVector(local.x,local.y,local.z)+shear*.38f;
            const auto target=CVector(1.65f*flow.x,1.65f*flow.y,.42f*flow.z+.20f*p.energy.temperature);
            // Exact integration of a parcel relaxing towards local flow.
            // Retain momentum outside the grid and on source extinction.
            const float drag=3.5f+6.f*std::min(1.f,p.energy.temperature);
            const float follow=1.f-std::exp(-drag*dt);
            p.drift+=target*dt+(p.velocity-target)*(follow/drag);
            p.velocity+=(target-p.velocity)*follow;
            p.spread=std::min(.38f,p.spread+.36f*shear.Magnitude()*dt);
            p.updated=now;
        }
        // Warm the lower scattering lobe. Keep upper smoke dark and let
        // old smoke continue rising as the source moves away or goes out.
        puff.heat=std::max(puff.heat,p.energy.temperature*.59f);
        puff.centre[0]+=p.drift.x;
        puff.centre[1]+=p.drift.y;
        puff.centre[2]+=p.drift.z;
        // Spread the same optical mass over a growing projected area.
        const float expansion=1.f+p.spread;
        puff.radius*=expansion;
        puff.density/=expansion*expansion;
    }
};
bool mistDrawn=false;
uint32 mistFrame=0;
struct Vapour {
    CVector origin,momentum;
    uint32 born;
    bool jet;
    float growth;
    bool active;
    pixel_fire::Stage stage;
    bool mist;
    CVector colour;
    float flux=1.f;
};
constexpr unsigned trailSlots=RE3_PIXEL_VAPOUR-32;
std::array<Vapour,trailSlots> vapour{};
// The visible door atomic changes when damage swaps the mesh. Check for
// translucent glazing above the waist, ignoring small trim and lights.
bool DoorGlass(RwFrame* frame){
    bool glass=false;
    RwFrameForAllObjects(frame,[](RwObject* obj,void* context)->RwObject*{
        auto* part=reinterpret_cast<RpAtomic*>(obj);
        if(!(RpAtomicGetFlags(part)&rpATOMICRENDER))return obj;
        auto* g=RpAtomicGetGeometry(part);
        if(!g || !RpGeometryGetTriangles(g))return obj;
        const auto* v=RpMorphTargetGetVertices(RpGeometryGetMorphTarget(g,0));
        if(!v || !RpGeometryGetNumVertices(g))return obj;
        float lo=v[0].z,hi=lo;
        for(int i=1;i<RpGeometryGetNumVertices(g);++i){
            lo=std::min(lo,v[i].z);hi=std::max(hi,v[i].z);
        }
        for(int i=0;i<RpGeometryGetNumTriangles(g);++i){
            const auto& tri=RpGeometryGetTriangles(g)[i];
            const auto alpha=RpMaterialGetColor(RpGeometryGetMaterial(g,tri.matId))->alpha;
            if(!alpha || alpha==255)continue;
            const auto* k=tri.v;
            if(std::max({v[k[0]].z,v[k[1]].z,v[k[2]].z})>lo+.66f*(hi-lo)){
                *static_cast<bool*>(context)=true;
                break;
            }
        }
        return obj;
    },&glass);
    return glass;
}

struct SmokeLine {
    struct Node {
        CVector pos{0,0,0},velocity{0,0,0};
        float strength=0,grey=0,spread=0,lift=0,life=0,fuel=0;
    };
    static constexpr int count=14;
    Node nodes[count]{};
    uint32 clock=0;
    // Inactive segments do not drag stale positions into a new stream.
    void advance(uint32 now,Node source,float spacing,const CVector& wind,bool exhaust){
        uint32 elapsed=now-clock;
        if(elapsed>350 || (source.strength>0 && nodes[0].strength>0 &&
           (nodes[0].pos-source.pos).MagnitudeSqr()>25.f)){
            for(auto& n:nodes)n.strength=0;
            elapsed=0;
        }
        clock=now;
        if(!elapsed){nodes[0]=source;return;}
        const int steps=std::max(1,int(std::ceil(elapsed*.001f/spacing)));
        const pixel_fire::StreamStep step(elapsed*.001f/steps,spacing);
        for(int sub=0;sub<steps;++sub){
            for(int i=count-1;i>0;--i){
                auto& n=nodes[i];
                const auto& from=nodes[i-1];
                const float strength=step.carry(n.strength,from.strength);
                if(strength<.0002f){n.strength=0;continue;}
                const float blend=from.strength*step.fraction/strength;
                n.pos+=(from.pos-n.pos)*blend;
                n.velocity+=(from.velocity-n.velocity)*blend;
                n.grey+=(from.grey-n.grey)*blend;
                n.spread+=(from.spread-n.spread)*blend;
                n.life+=(from.life-n.life)*blend;
                n.fuel+=(from.fuel-n.fuel)*blend;
                n.lift+=(from.lift-n.lift)*blend;
                n.strength=strength;
                const auto local=thermalAir.sample(n.pos);
                const auto air=wind+CVector(local.x,local.y,n.lift+.47f*local.z);
                n.velocity+=(air-n.velocity)*(1.f-std::exp(-step.dt*(exhaust?3.2f:2.4f)));
                auto delta=n.velocity*step.dt;
                CVector hit,normal;
                if(Surface(n.pos,n.pos+delta,hit,normal)){
                    const auto rest=n.pos+delta-hit;
                    n.pos=hit+normal*.018f+rest-normal*DotProduct(normal,rest);
                    n.velocity-=normal*std::min(0.f,DotProduct(n.velocity,normal));
                }else n.pos+=delta;
            }
            nodes[0]=source;
        }
    }
};
struct VehicleFlow {
    SmokeLine engine[pixel_fire::WakeBins],vents[5];
    float roof[4]{};
    int id=-1,model=-1;
    uint32 measured=0;
};
std::array<VehicleFlow,std::tuple_size<decltype(lids)>::value> flows{};
struct Tailpipe {
    SmokeLine stream;
    int id=-1;
    bool right=false,emitted=false;
    CVector local{0,0,0},position{0,0,0};
    float throttle=0,grey=0;
    uint32 last=0;
};
std::array<Tailpipe,48> pipes{};

// These are instantaneous samples of already advected material. Use one
// current-tick slot for stateless draws. The shader receives each volume
// separately, without integrating ambient velocity a second time.
struct AttachedSmoke {
    std::vector<Re3PixelPuff>& clouds;
    unsigned slot;
    uint32 now;
    static constexpr unsigned budget=240;
    unsigned draws=0;
    // Sample one fuel colour for the cabin, engine gaps and escaping gas.
    // Carry the colour with the stream as the entrained smoke cools.
    void add(const CVector& p,float radius,float grey,float density,float age=0,float heat=0,
             float fuel=0,float travel=0){
        if(draws>=budget || density<.001f || radius<.025f)return;
        CVector colour(grey,grey,grey*1.04f);
        if(fuel>0 && travel<1.2f){
            const auto tint=pixel_fire::Cool(travel,false,1.f).tint*fuel;
            const auto haze=HazeColour(.46f+.34f*std::sin((now%64000)*.001374447f-travel*.85f));
            colour+=(haze-colour)*tint;
        }
        clouds.push_back({{p.x,p.y,p.z},radius,{colour.x,colour.y,colour.z},density,
                          age,heat,slot,now});
        ++draws;
    }
    enum Kind { Engine, Vent, Pipe };
    void line(SmokeLine& stream,SmokeLine::Node input,const CVector& wind,Kind kind,float phase){
        if(draws>=budget)return;
        const bool pipe=kind==Pipe,vent=kind==Vent;
        const float spacing=pipe?.047f:vent?.065f:.175f;
        stream.advance(now,input,spacing,wind,pipe);
        const float seconds=(now%64000)*.001f;
        for(int i=0;i<SmokeLine::count;++i){
            const auto& q=stream.nodes[i];
            if(q.strength<.001f)continue;
            const float age=spacing*i;
            const float t=std::min(1.f,age/q.life);
            const float wave=std::sin((seconds-age)*2.94524f+phase);
            const float life=1.f-t*t*(3.f-2.f*t);
            const float r=(pipe?.083f:vent?.14f:.245f)+q.spread*std::sqrt(t)*(.79f+.065f*wave);
            const float strength=q.strength*life*(.95f+.09f*wave);
            // Share the material phase along the length. The moving
            // profile travels from the mouth, without periodic respawns.
            const float noise=.58f+.4f*std::sin(seconds*1.3744468f+phase)-.26f*age;
            add(q.pos,r,q.grey,strength,noise,kind==Engine?.085f*thermalAir.sample(q.pos).heat:0.f,
                q.fuel,age);
        }
    }
};
// Measure the underside in chassis coordinates from the active model.
// Take the lowest opaque overhead triangle at the seat and its shoulders.
// Reuse only scalar heights. No streamed vertex pointers survive the call.
void CabinCeiling(CAutomobile& car,const CVector& front,const CVector& back,
                  float width,float ceiling,float (&height)[4]){
    struct Roof { CVector point[4]; float top[4]; float spread; } roof{};
    roof.spread=width*.22f;
    for(int i=0;i<4;i++){
        roof.point[i]=CVector((i%2?1.f:-1.f)*width*.36f,(i<2?front.y:back.y)+.15f,front.z+.43f);
        roof.top[i]=ceiling;
    }
    if(car.m_rwObject && RwObjectGetType(car.m_rwObject)==rpCLUMP)
        RpClumpForAllAtomics(car.GetClump(),[](RpAtomic* part,void* context)->RpAtomic*{
            if(!(RpAtomicGetFlags(part)&rpATOMICRENDER))return part;
            auto& out=*static_cast<Roof*>(context);
            auto* g=RpAtomicGetGeometry(part);
            if(!g || !RpGeometryGetTriangles(g))return part;
            const auto* v=RpMorphTargetGetVertices(RpGeometryGetMorphTarget(g,0));
            if(!v)return part;
            const auto local=[part](CVector p){
                for(auto* f=RpAtomicGetFrame(part);f && RwFrameGetParent(f);f=RwFrameGetParent(f))
                    p=CMatrix(RwFrameGetMatrix(f))*p;
                return p;
            };
            for(int j=0;j<RpGeometryGetNumTriangles(g);j++){
                const auto& tri=RpGeometryGetTriangles(g)[j];
                if(RpMaterialGetColor(RpGeometryGetMaterial(g,tri.matId))->alpha<240)continue;
                const auto* k=tri.v;
                const auto a=local(CVector(v[k[0]]));
                const auto b=local(CVector(v[k[1]]))-a,c=local(CVector(v[k[2]]))-a;
                const auto n=CrossProduct(b,c);
                if(std::abs(n.z)<.00001f || n.z*n.z<.4f*n.MagnitudeSqr())continue;
                for(int i=0;i<4;i++)for(int s=-1;s<=1;s++){
                    auto d=out.point[i]-a;
                    d.x+=s*out.spread;
                    const float u=(d.x*c.y-d.y*c.x)/n.z,w=(b.x*d.y-b.y*d.x)/n.z;
                    if(u<0 || w<0 || u+w>1)continue;
                    const float z=a.z+u*b.z+w*c.z;
                    if(z>out.point[i].z)out.top[i]=std::min(out.top[i],z);
                }
            }
            return part;
        },&roof);
    std::copy_n(roof.top,4,height);
}
void CabinSmoke(Lid& lid,VehicleFlow& flow,AttachedSmoke& layer,float dt,bool active){
    using namespace pixel_fire;
    if(!active && lid.cabin.mass<.004f)return;
    auto* v=CPools::GetVehicle(lid.id);
    if(!v || !v->IsCar() || !v->GetColModel() || v->GetModelIndex()==MI_RCBANDIT)return;
    auto& car=*static_cast<CAutomobile*>(v);
    auto* model=static_cast<CVehicleModelInfo*>(CModelInfo::GetModelInfo(car.GetModelIndex()));
    const auto front=model->GetFrontSeatPosn(),back=model->m_positions[CAR_POS_BACKSEAT];
    if(front.MagnitudeSqr()<.001f)return;
    const auto& box=car.GetColModel()->boundingBox;
    const float width=std::clamp(.5f*(box.max.x-box.min.x),.55f,1.35f);
    const float z=std::min(box.max.z-.26f,front.z+.66f);
    constexpr int nodes[]={CAR_DOOR_LF,CAR_DOOR_RF,CAR_DOOR_LR,CAR_DOOR_RR};
    float gap[4]{};
    for(int i=0;i<4;i++){
        auto* frame=car.m_aCarNodes[nodes[i]];
        if(!frame)continue; // a coupe has no rear door
        const int door=DOOR_FRONT_LEFT+i;
        const auto& d=car.Doors[door];
        gap[i]=DoorOpening(d.m_fAngle-car.Doors[door].RetAngleWhenClosed(),
                           car.Damage.GetDoorStatus(door)==DOOR_STATUS_MISSING,DoorGlass(frame));
    }
    const float screen=car.m_aCarNodes[CAR_WINDSCREEN] &&
        car.Damage.GetPanelStatus(VEHPANEL_WINDSCREEN)==PANEL_STATUS_MISSING?1.f:0.f;
    CVector wind(0,0,0);
    const auto centre=car.GetMatrix()*CVector(0,front.y,z);
#ifdef RW_D3D9
    Re3PixelAirVelocity(&centre,wind);
#endif
    const auto relative=wind-car.GetMoveSpeed()*50.f;
    const auto stage=lid.burning?Stage::Burning:lid.stage;
    const float feed=stage==Stage::Steam?.048f:stage==Stage::HeavySteam?.095f:
                     stage==Stage::Smoke?.18f:stage==Stage::Soot?.29f:.36f;
    const bool rear=DotProduct(lid.bay-centre,car.GetForward())<0;
    const float intake=rear?.48f:1.f+.42f*screen;
    lid.cabin.advance(dt,active?feed*intake:0.f,stage,gap[0]+gap[2],gap[1]+gap[3],
                      screen,car.CarHasRoof(),relative.Magnitude());
    const float mass=lid.cabin.mass;
    if(mass<.004f)return;
    const float grey=Profile(lid.cabin.medium).grey,fuel=Fuel(lid.cabin.medium);
    const float opacity=1.f-std::exp(-2.2f*mass);
    const float phase=float(layer.now%64000)*.00009817477f;
    const float drift=std::clamp(.05f*DotProduct(relative,car.GetRight()),-.11f,.11f);
    const bool row=back.MagnitudeSqr()>.001f && back.y<front.y-.22f;
    if(flow.model!=car.GetModelIndex() || layer.now-flow.measured>1250){
        flow.model=car.GetModelIndex();
        flow.measured=layer.now;
        CabinCeiling(car,front,back,width,box.max.z,flow.roof);
    }
    const auto motion=car.GetMoveSpeed()*50.f;
    if(row){
        // Keep the front and rear haze connected above the centre console.
        const float top=*std::min_element(flow.roof,flow.roof+4);
        const auto middle=Contain(z,.34f,top,front.z-.04f,width*.7f);
        layer.add(car.GetMatrix()*CVector(drift,(front.y+back.y)*.5f+.15f,middle.height),
                  middle.radius,grey,opacity*.62f,.34f,0,fuel);
    }
    for(int i=0;i<(row?4:2);i++){
        const float side=i%2?1.f:-1.f;
        const float y=(i<2?front.y:back.y)+.15f;
        const float x=side*width*.36f+drift*.45f;
        const auto inside=Contain(z,.365f,flow.roof[i],front.z-.04f,width*.86f-std::abs(x));
        const auto p=car.GetMatrix()*CVector(x,y,inside.height);
        const float age=.38f+.25f*std::sin(phase*9.f+side);
        layer.add(p,inside.radius,grey,opacity*.76f,age,0,fuel);
        // From the free edge of a cracked door to the whole aperture.
        // On closure only smoke which has already escaped can drift.
        const float out=std::clamp(.76f+.11f*side*DotProduct(relative,car.GetRight()),.29f,1.f);
        const float edgeY=y-.29f*(1.f-gap[i]);
        const float top=flow.roof[i]-.16f;
        const auto edge=car.GetMatrix()*CVector(side*(width+.015f),edgeY,top-.12f);
        const auto vout=car.GetRight()*(side*(1.1f+1.6f*out))+car.GetUp()*.47f-
                        car.GetForward()*(.65f+.4f*gap[i]);
        if(gap[i]>.01f){
            for(float t:{.33f,.67f}){
                layer.add(p+(edge-p)*t,.15f,grey,opacity*gap[i]*out*.57f,age,0,fuel);
            }
        }
        layer.line(flow.vents[i],{edge,motion+vout,opacity*gap[i]*out*.66f,grey,.42f,1.08f,.84f,fuel},
                   wind*.46f,AttachedSmoke::Vent,float(i));
    }
    const auto glass=centre+car.GetForward()*.54f+car.GetUp()*.06f;
    layer.line(flow.vents[4],{glass,motion+car.GetForward()*.78f+car.GetUp()*.54f,
               opacity*screen*.29f,grey,.47f,.88f,.84f,fuel},wind*.61f,AttachedSmoke::Vent,4.f);
}

}
namespace {
struct Condensate { CVector point; float litres; uint32 time; };
std::array<Condensate,32> condensate{};
unsigned pendingMist=0;
}
float Re3PixelEvaporate(float x,float y,float z,float litres)
{
    const auto now=CTimer::GetTimeInMilliseconds();
    if(!thermalAir.started || now-thermalAir.clock>500 || !(litres>0))return 0;
    const CVector hit(x,y,z);
    float used=0;
    for(auto& region:thermalAir.regions){
        if(!region.active)continue;
        const auto v=hit-region.origin;
        used+=region.grid.evaporate(v.x,v.y,v.z,litres-used);
    }
    if(used>.0001f && pendingMist<condensate.size())
        condensate[pendingMist++]={hit,used,now};
    return used;
}
bool Re3PixelMapMist()
{
    return mistDrawn && mistFrame==CTimer::GetFrameCounter();
}

void Re3PixelExhaust(CParticle* p,const CVector& pipe,CVehicle& car)
{
    // Record the real model-space outlet once for each side, even when
    // the native game emits a throttle-dependent batch on one logical tick.
    if((pipe-TheCamera.GetPosition()).MagnitudeSqr()>55.f*55.f)return;
    const auto local=MultiplyInverse(car.GetMatrix(),pipe);
    const int id=CPools::GetVehicleRef(&car);
    const auto now=CTimer::GetTimeInMilliseconds();
    Tailpipe* free=nullptr;
    for(auto& q:pipes){
        if(q.id==id && q.right==(local.x>.025f)){free=&q;break;}
        if(!free && (q.id<0 || now-q.last>900))free=&q;
    }
    if(!free)return;
    auto& q=*free;
    if(q.id!=id || now-q.last>900)q.stream={};
    q.id=id;q.right=local.x>.025f;q.local=local;q.position=pipe;q.last=now;
    q.throttle=std::clamp(car.m_fGasPedal,0.f,1.f);
    if(p){
        q.grey=std::clamp((p->m_Color.red+p->m_Color.green+p->m_Color.blue)/765.f,.43f,.84f);
        smokeOwners[FireSlot(*p)]={id,unsigned(free-pipes.data())};
    }else if(!q.grey)q.grey=.64f;
}

void DrawPipes(AttachedSmoke& layer){
    // Nearby exhaust gets first use of the remaining volume budget.
    std::array<Tailpipe*,std::tuple_size<decltype(pipes)>::value> live{};
    const auto eye=TheCamera.GetPosition();
    unsigned count=0;
    for(auto& q:pipes){
        q.emitted=false;
        if(q.id<0 || layer.now-q.last>900)continue;
        live[count++]=&q;
    }
    std::sort(live.begin(),live.begin()+count,[&](const Tailpipe* a,const Tailpipe* b){
        return (a->position-eye).MagnitudeSqr()<(b->position-eye).MagnitudeSqr();
    });
    for(unsigned i=0;i<count && layer.draws<AttachedSmoke::budget;++i){
        auto& q=*live[i];
        auto* car=CPools::GetVehicle(q.id);
        if(!car){q.id=-1;continue;}
        const auto root=car->GetMatrix()*q.local;
        const auto distance=(root-TheCamera.GetPosition()).Magnitude();
        if(distance>55.f)continue;
        const auto motion=car->GetMoveSpeed()*50.f;
        CVector wind(0,0,0);
#ifdef RW_D3D9
        Re3PixelAirVelocity(&root,wind);
#endif
        const float running=std::clamp((160.f-float(layer.now-q.last))*.0125f,0.f,1.f);
        const float dilution=std::clamp((55.f-distance)*.1f,0.f,1.f)/(1.f+.085f*motion.Magnitude());
        const float opacity=running*dilution*(.123f+.11f*q.throttle);
        const auto velocity=motion-car->GetForward()*(1.68f+q.throttle*1.53f)+car->GetUp()*.09f;
        const unsigned before=layer.draws;
        layer.line(q.stream,{root,velocity,opacity,q.grey,.43f,.54f,.61f},
                   wind*.44f,AttachedSmoke::Pipe,float(q.id%73));
        q.emitted=layer.draws>before;
    }
}

bool Re3PixelDrawClouds()
{
    mistDrawn=false;
#ifdef RW_D3D9
    if (!Re3PixelUsesSurface() && Re3PixelParticleKind(PARTICLE_SMOKE)!=4) return false;
    // The native lists partition one pool. Stream samples use no gameplay particles.
    static std::vector<Re3PixelPuff> clouds;
    clouds.clear();
    FlameField field;
    const auto now = CTimer::GetTimeInMilliseconds();
    // Shed ignited vapour from the moving stream. It must keep drifting
    // and cooling after the additive flame particle has been recycled.
    static unsigned head=0;
    static uint32 previous=0;
    if(now-previous>500)for(auto& q:vapour)q.active=false;
    using pixel_fire::Stage;
    const auto emit=[&](CVector pos,CVector velocity,bool jet,float growth,Stage stage=Stage::Burning,float flux=1.f){
        vapour[head]={pos,velocity,now,jet,growth,true,stage,false,CVector(0,0,0),flux};
        head=(head+1)%unsigned(vapour.size());
    };
    // Send cooled droplets through the existing steam transport and lighting.
    for(unsigned i=0;i<pendingMist;++i){
        const auto& q=condensate[i];
        if(now-q.time>250)continue;
        const float strength=std::min(1.f,q.litres*16.f);
        emit(q.point+CVector(0,0,.08f),CVector(0,0,.85f),false,.96f,Stage::Steam,strength);
    }
    pendingMist=0;
    unsigned bands=now/64!=previous/64?3u:0u;
    const auto nearby=[](const Lid& lid){
        return lid.valid && CTimer::GetFrameCounter()-lid.frame<=1 &&
               (lid.exit-TheCamera.GetPosition()).MagnitudeSqr()<=85.f*85.f;
    };
    AttachedSmoke layer{clouds,RE3_PIXEL_PARTICLES+trailSlots,now};
    const float cabinDt=std::min(100u,now-previous)*.001f;
    // Spend the bounded near-field budget on the nearest cars first.
    // Other vehicles retain their detached trails in the shared pool.
    std::array<Lid*,std::tuple_size<decltype(lids)>::value> order{};
    unsigned used=0;
    for(auto& lid:lids){
        lid.emitted=false;
        if(!lid.valid)continue;
        if(now-previous>500)lid.cabin={};
        if(nearby(lid) || lid.cabin.mass>=.004f)order[used++]=&lid;
    }
    const auto camera=TheCamera.GetPosition();
    std::sort(order.begin(),order.begin()+used,[&](const Lid* a,const Lid* b){
        return (a->exit-camera).MagnitudeSqr()<(b->exit-camera).MagnitudeSqr();
    });
    for(unsigned index=0;index<used;index++){
        auto& lid=*order[index];
        auto& flow=flows[&lid-lids.data()];
        if(flow.id!=lid.id){flow={};flow.id=lid.id;}
        CabinSmoke(lid,flow,layer,cabinDt,nearby(lid));
        if(!nearby(lid)){
            for(auto& line:flow.engine)layer.line(line,{},CVector(0,0,0),AttachedSmoke::Engine,0);
            continue;
        }
        if(lid.burning){
            const float burst=pixel_fire::Ignition(now-lid.ignition.start);
            const float time=float(now%64000)*.0081f+float(lid.id%127);
            const auto forward=CrossProduct(lid.up,lid.across);
            for(size_t i=0;i<lid.streams.size();++i){
                const auto& stream=lid.streams[i];
                const auto offset=stream.root-lid.exit;
                const float x=DotProduct(offset,lid.across),y=DotProduct(offset,forward);
                const auto flame=pixel_fire::DancingFlame(time,i,x,y);
                const float pulse=.88f+.33f*std::sin(.61f*time+5.f*x+3.f*y);
                const float flux=std::min(stream.weight*pixel_fire::Directions,1.65f);
                field.add(stream.escape+CVector(0,0,.12f+.14f*flame.height),
                          flux*(pulse*flame.heat+.54f*burst));
            }
        }
        const auto forward=CrossProduct(lid.up,lid.across);
        const auto stage=lid.burning?Stage::Burning:lid.stage;
        const auto profile=pixel_fire::Profile(stage);
        CVector wind(0,0,0);
        Re3PixelAirVelocity(&lid.exit,wind);
        const float time=.001f*(now%64000);
        const unsigned before=layer.draws;
        struct Wake {
            CVector pos{0,0,0},velocity{0,0,0};
            float mass=0;
        } wake[pixel_fire::WakeBins];
        for(const auto& s:lid.streams){
            const auto delta=s.escape-lid.exit;
            const auto radial=delta.MagnitudeSqr()<.005f?s.direction:delta;
            const float length=s.path.covered*s.path.step;
            const auto jet=s.direction*(.12f+.21f*std::min(length,1.f))+
                           CVector(0,0,.68f+.31f*lid.exposure);
            // Integrate the sheet where it turns upward. Overlapping
            // kernels sample a single moving material in world space.
            const float density=profile.density*s.weight;
            if(s.path.covered){
                layer.add(s.escape+jet*.084f,.235f,profile.grey,density*15.f,0,0,pixel_fire::Fuel(stage));
            }
            pixel_fire::ScatterWake(DotProduct(radial,lid.across),DotProduct(radial,forward),s.weight,
                [&](int k,float w){
                    wake[k].pos+=s.escape*w;
                    wake[k].velocity+=jet*w;
                    wake[k].mass+=w;
                });
        }
        // The first part of the rise becomes visible as the lid lifts.
        // Integrate over the deck itself, including areas far from a lip.
        for(int i=0;i<pixel_fire::Directions;i++){
            const float room=lid.clearance[i];
            if(room<.1f)continue;
            const float r=std::min(.34f,room*.48f);
            layer.add(lid.bed[i]+lid.up*r,r,profile.grey,
                      profile.density*pixel_fire::UnderPanel(room)*.31f,0,0,pixel_fire::Fuel(stage));
        }
        for(int k=0;k<pixel_fire::WakeBins;k++){
            const auto& port=wake[k];
            const float phase=k*2.399963f;
            if(port.mass<1.e-6f){
                layer.line(flow.engine[k],{},wind*.68f,AttachedSmoke::Engine,phase);
                continue;
            }
            const float curl=.5f*std::sin(time*2.7f+phase)+.5f*std::sin(time*4.5f+phase);
            const auto jet=port.velocity*(1.f/port.mass)+
                CrossProduct(lid.up,port.velocity)*(.48f*curl/port.mass);
            const auto mouth=port.pos*(1.f/port.mass)+jet*(.20f-.12f*lid.exposure);
            const float density=profile.density*1.76f*port.mass;
            layer.line(flow.engine[k],{mouth,lid.motion+jet,density,profile.grey,
                       profile.spread,profile.lift,std::min(2.28f,profile.life),pixel_fire::Fuel(stage)},
                       wind*.68f,AttachedSmoke::Engine,phase);
        }
        lid.emitted=layer.draws>before;
    }
    DrawPipes(layer);
    // Map-authored permanent mist has its own colour and ground probe.
    // Ordinary weather fog is already drawn by PixelWeather.
    for(int i=0;i<CPointLights::NumLights;++i){
        const auto& light=CPointLights::aLights[i];
        if(light.type!=CPointLights::LIGHT_FOGONLY_ALWAYS)continue;
        const auto delta=light.coors-TheCamera.GetPosition();
        const float distance=delta.Magnitude();
        if(distance>=22.f)continue;
        const auto offset=unsigned(std::abs(light.coors.x*169.f+light.coors.y*73.f))%490u;
        const auto tick=(now+offset)/490u;
        if(tick==(previous+offset)/490u)continue;
        CColPoint contact;
        CEntity* target=nullptr;
        if(!CWorld::ProcessVerticalLine(light.coors,light.coors.z-20.f,contact,target,
                                       true,false,false,false,true,false,nullptr))continue;
        const float theta=float(tick%89)*2.399963f+float(offset);
        auto& mist=vapour[head];
        emit(contact.point+CVector(2.4f*std::cos(theta),2.4f*std::sin(theta),1.6f),
             CVector(0,0,0),false,std::min(1.f,(22.f-distance)/5.5f));
        mist.mist=true;
        // The native light already fades its RGB over the final 5.5 m.
        // Shift that fade to opacity so the mist does not turn black.
        mist.colour=CVector(light.red,light.green,light.blue)*(1.f/std::max(.01f,mist.growth));
    }
    const auto elapsed=std::min(100u,now-previous);
    previous=now;
    for (int type=0; type<MAX_PARTICLES; ++type) {
        const auto& system = mod_ParticleSystemManager.m_aParticles[type];
        if (!system.m_pParticles) continue;
        const int kind = Re3PixelParticleKind(type);
        const bool fire = kind>=SustainedFlame && kind<=FlashFlame;
        if (!fire && !Re3PixelSmokeType(type)) continue;
        if (fire && !Re3PixelDeferFlame(type)) continue;
        for (auto* p=system.m_pParticles; p; p=p->m_pNext) {
            if (!p->m_nAlpha || !(p->m_fSize>0)) continue;
            const auto& pos = p->m_vecPosition;
            const float alpha = p->m_nAlpha/255.f;
            const float intensity = p->m_nColorIntensity/255.f;
            const auto born = FireBirth(*p);
            const float age = (now-born)*.001f;
            if (fire) {
                const auto source = FireSource(*p);
                const bool jet = source == Source::Jet;
                if(source!=Source::Bay && age<.38f)
                    field.add(pos,alpha*intensity*(jet?.72f:1.f));
                if((kind==BlastFront || type==PARTICLE_FLAME || type==PARTICLE_CARFLAME) &&
                   pixel_fire::OpenSmoke(source) &&
                   now-born>=46 && now-born-46<elapsed && (pos-TheCamera.GetPosition()).MagnitudeSqr()<55.f*55.f){
                    // Follow one cohort of the actual flame through burnout.
                    // Native short-lived smoke remains the fine contact layer.
                    if(kind==BlastFront){
                        const float size=std::clamp(p->m_fSize,.65f,2.2f);
                        const int count=size>1.5f?4:1;
                        for(int i=0;i<count;i++){
                            const float a=FireSlot(*p)*2.39996f+float(i)*1.5708f;
                            const auto outward=CVector(std::cos(a),std::sin(a),.8f)*size;
                            emit(pos+outward*.17f,p->m_vecVelocity*10.f+outward*1.35f,
                                 false,size,Stage::OpenFlame,1.65f);
                        }
                    }else emit(pos,p->m_vecVelocity*10.f+CVector(0,0,1.25f),false,
                               source==Source::Pool?1.f:.74f,Stage::OpenFlame);
                }
                if (!jet && source != Source::Engine) continue;
                // Two age bands cover the inner stream and its spreading end.
                const unsigned band=age>=.05f && age<.14f?1u:age>=.29f && age<.43f?2u:0u;
                if(jet && (bands&band)){
                    bands&=~band;
                    // Each native shot inserts five progressively slower
                    // particles at the list head. Sample more than the slow
                    // inner lane so the vapour follows the length of the jet.
                    const auto* lane=p;
                    const unsigned skip=band==1?0u:1u+(now/64)%3;
                    for(unsigned j=0;j<skip && lane->m_pNext &&
                        FireBirth(*lane->m_pNext)==born;++j)lane=lane->m_pNext;
                    const auto direction=lane->m_vecVelocity;
                    const float swirl=std::sin(float(born%4096)*.02454f);
                    const auto roll=CVector(-direction.y,direction.x,0)*(swirl*5.2f);
                    emit(lane->m_vecPosition,direction*16.f+roll+CVector(0,0,1.f+.69f*swirl),
                         true,1.17f+.26f*swirl);
                }
                // The luminous fuel boundary cools into a growing soot plume.
                // Keep it above the additive core, including after trigger release.
                const float cool = jet ? (std::min)(1.f,age/.78f) : 1.f-intensity;
                const float eddy = std::sin(float(born%4096)*.02454f+age*7.f);
                const float radius = jet ? .15f+(.87f+.15f*eddy)*cool : p->m_fSize*(.7f+.66f*cool);
                const float lift = jet ? .05f+cool*(.94f+.26f*eddy)+age*.6f : p->m_fSize*(.24f+2.4f*cool);
                const float glow = jet ? 1.5f*(1.f-cool)*(1.f-cool) : 1.16f*intensity*intensity;
                const float density = jet ? (std::min)(1.f,(2.f-age)*1.8f)*1.35f : intensity*.65f;
                clouds.push_back({{pos.x,pos.y,pos.z+lift},radius,
                    {.085f,.078f,.075f},alpha*density,age*.62f,glow,FireSlot(*p),born});
            } else {
                const auto slot=FireSlot(*p);
                const auto& owner=smokeOwners[slot];
                if(FireSource(*p)==Source::Bay && owner.replaced(lids))continue;
                if(type==PARTICLE_EXHAUST_FUMES && owner.replaced(pipes))continue;
                const auto life=(p->m_nTimeWhenWillBeDestroyed-born)*.001f;
                const float fade=std::clamp((life-age)/std::max(.001f,std::min(.28f,life*.42f)),0.f,1.f);
                const bool soot = type==PARTICLE_ENGINE_SMOKE || type==PARTICLE_ENGINE_SMOKE2 ||
                                  type==PARTICLE_CARFLAME_SMOKE || type==PARTICLE_FIREBALL_SMOKE;
                const float lift = soot ? age*1.35f : 0.f;
                const bool dust=type==PARTICLE_WHEEL_DIRT || type==PARTICLE_HELI_DUST || type==PARTICLE_CARCOLLISION_DUST ||
                                type==PARTICLE_PEDFOOT_DUST;
                const float radius=p->m_fSize*(soot?1.24f:1.06f)+lift*.29f;
                // Vents repeatedly shed overlapping parcels at a fixed point.
                // Keep the density low enough to see the gaps between rolls.
                const bool vent=type==PARTICLE_STEAM_NY || type==PARTICLE_STEAM_NY_SLOWMOTION;
                const float opacity=fade*alpha*intensity*(soot?1.32f:dust?.48f:vent?.31f:.93f);
                const float scale=(vent?.82f:1.f)/255.f;
                const auto& c = p->m_Color;
                clouds.push_back({{pos.x,pos.y,pos.z+lift},radius,
                    {c.red*scale,c.green*scale,c.blue*scale},
                    opacity,age,0,slot,born});
            }
        }
    }
    for(unsigned i=0;i<vapour.size();++i){
        auto& q=vapour[i];
        if(!q.active)continue;
        const float age=(now-q.born)*.001f;
        if(q.mist){
            const float t=age/2.95f;
            if(t>=1.f){q.active=false;continue;}
            const auto& c=q.colour;
            clouds.push_back({{q.origin.x,q.origin.y,q.origin.z},3.5f+2.f*t,
                {c.x,c.y,c.z},q.growth*.65f*t*(1.f-t),age,0,RE3_PIXEL_PARTICLES+i,q.born});
            continue;
        }
        const auto plume=pixel_fire::Profile(q.stage);
        if(age>=(q.jet?1.82f:plume.life)){q.active=false;continue;}
        const auto medium=q.jet ? pixel_fire::Cool(age,true,q.growth) :
                                 pixel_fire::EngineCloud(q.stage,age,q.growth);
        const float rise=q.jet?1.27f:plume.lift*(.73f+.27f*std::min(1.f,age));
        const auto pos=q.origin+q.momentum*((1.f-std::exp(-age*3.f))/3.f)+
                       CVector(0,0,rise*age);
        const float phase=float(q.born%3072)*.006136f+i*1.72f;
        const auto haze=HazeColour(.42f+.38f*std::sin(phase+age*1.36f)+age*.11f);
        const float tint=medium.tint;
        const auto base=q.jet?CVector(.15f,.145f,.15f):CVector(plume.grey,plume.grey,plume.grey*1.04f);
        const auto colour=base*(1.f-tint)+haze*tint;
        // Give individual folds time to separate as soot forms, then
        // entrain clear air into old lobes instead of a solid black column.
        const float maturity=std::min(1.f,age/plume.life);
        const float mix=q.jet?1.f:.90f+.10f*maturity;
        const float density=q.jet?1.25f:std::clamp(q.growth,.76f,1.15f)*(1.f-.35f*maturity);
        clouds.push_back({{pos.x,pos.y,pos.z},medium.radius*mix,
            {colour.x,colour.y,colour.z},medium.density*density*q.flux,
            age,medium.heat*.085f,RE3_PIXEL_PARTICLES+i,q.born});
    }
    thermalAir.advance(field,now);
    for(auto& cloud:clouds)if(cloud.slot<RE3_PIXEL_PARTICLES+trailSlots)field.heat(cloud,now);
    mistFrame=CTimer::GetFrameCounter();
    mistDrawn=Re3PixelSmoke(clouds.data(),unsigned(clouds.size()));
    return mistDrawn;
#else
    return false;
#endif
}

void Re3PixelDrawGas()
{
    // Fallback when volume rendering is unavailable. Draw directly
    // from live flame positions to avoid allocating a second particle stream.
    const auto& steam = mod_ParticleSystemManager.m_aParticles[PARTICLE_STEAM2];
    if (!steam.m_ppRaster || !*steam.m_ppRaster || !Re3PixelUsesSurface()) return;
    bool bound = false;
    for (const auto type : {PARTICLE_FIREBALL, PARTICLE_CARFLAME}) {
        if (!Re3PixelDeferFlame(type)) continue;
        for (auto* p = mod_ParticleSystemManager.m_aParticles[type].m_pParticles; p; p = p->m_pNext) {
            const auto source = FireSource(*p);
            if (source != Source::Engine && source != Source::Jet) continue;
            const bool jet = source == Source::Jet;
            const float heat = p->m_nColorIntensity * p->m_nAlpha / 65025.f;
            // Sample the same gradient when the cloud pass is unavailable.
            const float age = 1.f - heat;
            const auto haze=HazeColour(age);
            const int alpha = int((jet ? 92.f : 68.f) * heat * (.5f + age));
            if (!alpha || p->m_fSize <= 0) continue;
            CVector screen;
            float w,h;
            const float lift = jet ? 3.2f*age*age : 1.65f*age;
            const CVector centre = p->m_vecPosition + CVector(0,0,lift);
            if (!CSprite::CalcScreenCoors(centre,&screen,&w,&h,true)) continue;
            if (!bound) {
                RwRenderStateSet(rwRENDERSTATETEXTURERASTER,*steam.m_ppRaster);
                bound = true;
            }
            const float radius = p->m_fSize * (jet ? 1.74f : 1.23f) + .09f;
            CSprite::RenderBufferedOneXLUSprite(screen.x,screen.y,screen.z,
                radius*w,radius*h,
                uint8(255*haze.x),uint8(255*haze.y),uint8(255*haze.z),
                255,1.f/screen.z,uint8(alpha));
        }
    }
    if (bound) CSprite::FlushSpriteBuffer();
}

bool Re3PixelDeferFlame(int type)
{
    if(type<0 || type>=MAX_PARTICLES)return false;
    const int kind=Re3PixelParticleKind(type);
    if(kind<SustainedFlame || kind>FlashFlame)return false;
    const auto& system=mod_ParticleSystemManager.m_aParticles[type];
    if(system.Flags & (DRAW_OPAQUE | DRAW_DARK | DRAWTOP2D))return false;
    // A flash uses the flame raster, never its original sprite sequence.
    if(kind==FlashFlame)return gpFlame5Tex && gpFlame5Tex->raster;
    if(!system.m_ppRaster || !*system.m_ppRaster)return false;
    if(kind==BlastFront && system.m_nFinalAnimationFrame){
        if(system.m_nFinalAnimationFrame>=Re3PixelRasterCount(system.m_ppRaster))return false;
        for(int i=1;i<=system.m_nFinalAnimationFrame;i++)if(!system.m_ppRaster[i])return false;
    }
    return true;
}

namespace {
// Subtract a finite cover from a flame triangle. Retain the outside
// fragments and interpolate the texture and colour at every cut. A
// centreline test alone cannot protect the width of a curling tongue.
struct FireVertex {
    CVector position,colour;
    float u,v;
};
struct FireTriangle { FireVertex p[3]; };
struct HeatHaze;
struct FirePlume;
struct FireBatch {
    HeatHaze* haze=nullptr;
    FirePlume* plume=nullptr;
    CVector origin;
    std::vector<FireTriangle> pending,next;
    RwIm3DVertex vertices[1536];
    int count=0;

    void flush(){
        if(count && RwIm3DTransform(vertices,count,nullptr,rwIM3D_VERTEXUV)){
            static auto order=[]{
                std::array<RwImVertexIndex,1536> indices{};
                for(int i=0;i<1536;++i)indices[i]=RwImVertexIndex(i);
                return indices;
            }();
            RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST,order.data(),count);
            RwIm3DEnd();
        }
        count=0;
    }
    void submit(const FireTriangle& triangle){
        if(count==1536)flush();
        for(const auto& p:triangle.p){
            auto* v=&vertices[count++];
            const auto world=origin+p.position;
            RwIm3DVertexSetPos(v,world.x,world.y,world.z);
            RwIm3DVertexSetU(v,p.u);
            RwIm3DVertexSetV(v,p.v);
            RwIm3DVertexSetRGBA(v,uint8(p.colour.x),uint8(p.colour.y),uint8(p.colour.z),255);
        }
    }
    static bool separated(const Cover& cover,const FireTriangle& triangle){
        // Most raised flames are entirely above the bonnet. Test its
        // upper plane first and retain the original split order below.
        for(int i=Cover::planes-1;i>=0;--i){
            if(cover.inside(i,triangle.p[0].position)<=0 &&
               cover.inside(i,triangle.p[1].position)<=0 &&
               cover.inside(i,triangle.p[2].position)<=0)return true;
        }
        return false;
    }
    void cut(const Cover& cover,const FireTriangle& triangle){
        // Each split of a convex polygon adds at most one vertex.
        constexpr int capacity=3+Cover::planes;
        FireVertex polygon[capacity],keep[capacity],outside[capacity];
        const auto start=next.size();
        int n=3;
        std::copy_n(triangle.p,n,polygon);
        for(int i=0;i<Cover::planes && n>=3;++i){
            int in=0,out=0;
            auto a=polygon[n-1];
            float da=cover.inside(i,a.position);
            for(int j=0;j<n;++j){
                const auto b=polygon[j];
                const float db=cover.inside(i,b.position);
                if((da<0)!=(db<0)){
                    const float t=da/(da-db);
                    const FireVertex intersection{a.position+(b.position-a.position)*t,
                        a.colour+(b.colour-a.colour)*t,a.u+(b.u-a.u)*t,a.v+(b.v-a.v)*t};
                    keep[in++]=outside[out++]=intersection;
                }
                if(db<0)outside[out++]=b;
                else keep[in++]=b;
                a=b; da=db;
            }
            for(int j=2;j<out;++j)next.push_back({{outside[0],outside[j-1],outside[j]}});
            n=in;
            std::copy_n(keep,n,polygon);
        }
        // No overlap after all planes. Discard unnecessary splits.
        if(n<3){
            next.resize(start);
            next.push_back(triangle);
        }
    }
    std::vector<const Cover*> nearby;
    template<size_t N>
    void draw(const std::vector<Cover>& covers,FireVertex (&verticesIn)[N],size_t used,const RwImVertexIndex* indices,int size){
        if(!size || !used || used>N)return;
        // Local coordinates preserve narrow seams. Transform each shared
        // vertex once and bound the whole patch before testing triangles.
        for(size_t i=0;i<used;++i)verticesIn[i].position-=origin;
        CVector lo=verticesIn[0].position,hi=lo;
        for(size_t i=1;i<used;++i){
            const auto& p=verticesIn[i].position;
            lo.x=std::min(lo.x,p.x);lo.y=std::min(lo.y,p.y);lo.z=std::min(lo.z,p.z);
            hi.x=std::max(hi.x,p.x);hi.y=std::max(hi.y,p.y);hi.z=std::max(hi.z,p.z);
        }
        nearby.clear();
        for(const auto& c:covers){
            bool outside=false;
            for(int j=Cover::planes-1;j>=0;--j){
                const auto axis=j==4?-c.axis[0]:c.axis[j];
                const CVector corner(axis.x>0?hi.x:lo.x,axis.y>0?hi.y:lo.y,axis.z>0?hi.z:lo.z);
                if(c.inside(j,corner)<-.0001f){outside=true;break;}
            }
            if(!outside)nearby.push_back(&c);
        }
        for(int i=0;i<size;i+=3){
            const FireTriangle input{{verticesIn[indices[i]],verticesIn[indices[i+1]],verticesIn[indices[i+2]]}};
            if(nearby.empty()){submit(input);continue;}
            pending.clear();
            pending.push_back(input);
            for(const auto* item:nearby){
                const auto& cover=*item;
                // Keep a disjoint batch in place. Copy a prefix only if this
                // cover can actually split at least one pending triangle.
                size_t first=0;
                while(first<pending.size() && separated(cover,pending[first]))++first;
                if(first==pending.size())continue;
                next.assign(pending.begin(),pending.begin()+first);
                cut(cover,pending[first]);
                for(size_t j=first+1;j<pending.size();++j){
                    if(separated(cover,pending[j]))next.push_back(pending[j]);
                    else cut(cover,pending[j]);
                }
                pending.swap(next);
                if(pending.empty())break;
            }
            for(const auto& triangle:pending)submit(triangle);
        }
    }
};
// Local adaptation of the rising front-buffer samples in San Andreas
// CPostEffects::HeatHazeFX (gta-reversed, source/game_sa/PostEffects.cpp).
// Use a feathered grid per hot region, with the original scene depth test.
// Neighbouring flames sample the same image, never each other's output.
struct HeatPatch { float x,y,z,rx,ry,power; };
struct HeatHaze {
    static constexpr int cols=9,rows=13;
    std::array<HeatPatch,180> patches;
    unsigned count=0;

    void add(const CVector& point,float radius,float height,float energy){
        CVector screen;
        float w,h;
        if(energy<.11f || !CSprite::CalcScreenCoors(point,&screen,&w,&h,true))return;
        const float rx=std::min(w*radius,.29f*SCREEN_WIDTH);
        const float ry=std::min(h*height,.52f*SCREEN_HEIGHT);
        if(rx<5 || ry<6 || screen.x<-rx || screen.y<-ry ||
           screen.x>SCREEN_WIDTH+rx || screen.y>SCREEN_HEIGHT+ry)return;
        const float power=std::min(1.f,energy)*std::min(1.f,rx/32.f);
        for(unsigned i=0;i<count;++i){
            auto& p=patches[i];
            if(std::abs(p.z-screen.z)>.85f || std::abs(screen.x-p.x)>.62f*p.rx ||
               std::abs(screen.y-p.y)>.62f*p.ry)continue;
            p.power=std::min(1.f,std::max(power,p.power)+.11f);
            return;
        }
        if(count<patches.size())patches[count++]={screen.x,screen.y,screen.z,rx,ry,power};
    }

    void render(uint32 now){
        // Keep a full-size refraction target across short gaps between
        // bursts, then retire it when heat has left the screen.
        static uint32 lastHeat=0;
        if(!count || !Scene.camera){
            if(heatScene && now-lastHeat>=5000)ReleaseHeatScene();
            return;
        }
        lastHeat=now;
        auto* src=RwCameraGetRaster(Scene.camera);
        if(!src)return;
        const int width=RwRasterGetWidth(src),height=RwRasterGetHeight(src);
        if(width<2 || height<2)return;
        if(heatScene && (RwRasterGetWidth(heatScene)!=width || RwRasterGetHeight(heatScene)!=height))
            ReleaseHeatScene();
        if(!heatScene)heatScene=RwRasterCreate(width,height,32,rwRASTERTYPECAMERATEXTURE|rwRASTERFORMAT888);
        if(!heatScene)return;
        RwRasterPushContext(heatScene);
        auto* copy=RwRasterRenderFast(src,0,0);
        RwRasterPopContext();
        if(!copy)return;
        const float nearZ=CDraw::GetNearClipZ(),farZ=CDraw::GetFarClipZ();
        const float scale=height/720.f;
        const float seconds=(now%64000)*.001f;
        WithFlareState(heatScene,[&]{
            RwUInt32 filter=0,address=0;
            RwRenderStateGet(rwRENDERSTATETEXTUREADDRESS,&address);
            RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS,(void*)rwTEXTUREADDRESSCLAMP);
            RwRenderStateGet(rwRENDERSTATETEXTUREFILTER,&filter);
            RwRenderStateSet(rwRENDERSTATETEXTUREFILTER,(void*)rwFILTERLINEAR);
            RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)rwBLENDSRCALPHA);
            RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)rwBLENDINVSRCALPHA);
            RwIm2DVertex vertices[cols*rows];
            static auto indices=[](){
                std::array<RwImVertexIndex,6*(rows-1)*(cols-1)> list{};
                int k=0;
                for(int y=1;y<rows;++y)for(int x=1;x<cols;++x){
                    const int i=y*cols+x;
                    for(int j:{i-cols-1,i-cols,i-1,i-1,i-cols,i})list[k++]=RwImVertexIndex(j);
                }
                return list;
            }();
            for(unsigned i=0;i<count;++i){
                const auto& p=patches[i];
                const float z=RwIm2DGetNearScreenZ()+(p.z-nearZ)*(RwIm2DGetFarScreenZ()-RwIm2DGetNearScreenZ())
                    *farZ/((farZ-nearZ)*p.z);
                for(int y=0;y<rows;++y)for(int x=0;x<cols;++x){
                    const float u=2.f*x/(cols-1)-1.f,v=2.f*y/(rows-1)-1.f;
                    const float sx=p.x+p.rx*u,sy=p.y+p.ry*v;
                    const auto wave=pixel_fire::Refraction(sx/scale,sy/scale,u,v,seconds);
                    auto* vert=&vertices[y*cols+x];
                    RwIm2DVertexSetScreenX(vert,sx);
                    RwIm2DVertexSetScreenY(vert,sy);
                    RwIm2DVertexSetScreenZ(vert,z);
                    RwIm2DVertexSetRecipCameraZ(vert,1.f/p.z);
                    RwIm2DVertexSetU(vert,(sx+scale*wave.x*p.power)/width,1.f/p.z);
                    RwIm2DVertexSetV(vert,(sy+scale*wave.y*p.power)/height,1.f/p.z);
                    RwIm2DVertexSetIntRGBA(vert,255,255,255,uint8(200.f*wave.weight*p.power));
                }
                RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST,vertices,cols*rows,
                                             indices.data(),int(indices.size()));
            }
            RwRenderStateSet(rwRENDERSTATETEXTUREFILTER,(void*)(uintptr)filter);
            RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS,(void*)(uintptr)address);
        });
    }
};

// Transport luminous material independently of the current openings.
// The rolling Eulerian air grid drives a Lagrangian plume. A lobe retains
// its velocity after a gust or a change to the emitting panel.
struct FirePlume {
    struct Parcel {
        CVector pos,velocity,wind,tail;
        float age,life,radius,energy;
        int vehicle;
    };
    std::array<Parcel,1536> particles{};
    unsigned head=0,used=0;
    uint32 clock=0,tick=0;
    bool emit=false;
    void advance(uint32 now){
        const uint32 elapsed=now-clock;
        if(elapsed>350){
            for(unsigned i=0;i<used;++i)particles[i].life=0;
            head=used=0;
        }
        clock=now;
        // Keep the emission budget independent of display refresh.
        constexpr uint32 cadence=50;
        emit=now-tick>=cadence;
        if(emit)tick=now-(now-tick)%cadence;
        if(!elapsed || !used)return;
        const float dt=.001f*elapsed;
        const float momentum=1.f-std::exp(-dt*9.f),trail=1.f-std::exp(-dt*12.f);
        int previousId=-1;
        const Lid* owner=nullptr;
        for(unsigned i=0;i<used;++i){
            auto& p=particles[i];
            if(p.life<=0)continue;
            p.age+=dt;
            if(p.age>=p.life){p.life=0;continue;}
            const auto v=thermalAir.sample(p.pos);
            // Exchange momentum progressively, so that a rising fold
            // trails the eddy at its base instead of pivoting as a unit.
            const float heat=1.f-p.age/p.life;
            const auto target=p.wind+CVector(2.3f*v.x,2.3f*v.y,1.37f+1.06f*heat+.46f*v.z);
            p.velocity+=(target-p.velocity)*momentum;
            const auto step=p.velocity*dt;
            auto next=p.pos+step;
            // Keep sliding along a folding bonnet. Native particles
            // already handle world contact at their root.
            if(p.vehicle>=0){
                if(previousId!=p.vehicle){
                    previousId=p.vehicle;
                    owner=nullptr;
                    for(const auto& lid:lids)if(lid.valid && lid.id==previousId &&
                       CTimer::GetFrameCounter()-lid.frame<=1){owner=&lid;break;}
                }
                if(owner){
                    float t=1.001f;
                    CVector hit,normal;
                    PanelHit(*owner,p.pos,step,t,hit,normal);
                    if(t<=1.f){
                        next+=normal*(.025f-DotProduct(next-hit,normal));
                        p.velocity-=normal*std::min(0.f,DotProduct(p.velocity,normal));
                    }
                }
            }
            p.tail+=(p.pos-p.tail)*trail;
            p.pos=next;
        }
        // Preserve ring order across idle periods, but skip inactive tails.
        while(used && particles[used-1].life<=0)--used;
    }

    void inject(const CVector& root,const CVector& wind,const CVector& motion,
                float radius,float height,float energy,int vehicle){
        if(!emit || energy<.035f || height<.15f || radius<.04f)return;
        const auto v=thermalAir.sample(root+CVector(0,0,.24f));
        const auto drift=wind*(.49f/(1.f+.08f*wind.Magnitude()));
        const float strength=std::clamp(.65f+.45f*v.heat+.14f*v.z,.65f,1.32f);
        const float life=std::clamp(.095f+.36f*height*strength,.18f,.76f);
        const unsigned slot=head++%unsigned(particles.size());
        used=std::max(used,slot+1);
        auto& p=particles[slot];
        p={root+CVector(0,0,.075f),motion+drift+CVector(v.x,v.y,1.68f+.6f*v.z),drift,
           root,0,life,radius,energy,vehicle};
    }

    void draw(FireBatch& batch){
        batch.origin=TheCamera.GetPosition();
        const auto right=TheCamera.GetRight(),up=TheCamera.GetUp();
        const Lid* cached=nullptr;
        int previousId=-1;
        for(unsigned i=0;i<used;++i){
            const auto& p=particles[i];
            if(p.life<=0)continue;
            const float t=p.age/p.life;
            const float temp=std::min(1.f,thermalAir.sample(p.pos).heat);
            const float fade=std::min(1.f,t*5.f)*(1.f-t*t*t);
            const float gain=std::min(1.f,p.energy*fade*(.72f+.55f*temp));
            if(gain<.012f)continue;
            const float radius=p.radius*(.77f+.21f*temp)*(1.f-.72f*t*t);
            auto view=batch.origin-p.pos;
            if(view.MagnitudeSqr()<.16f)continue;
            view.Normalise();
            auto axis=p.velocity-view*DotProduct(p.velocity,view);
            const float speed=axis.Magnitude();
            if(speed<.15f)axis=up;
            else axis.Normalise();
            auto across=CrossProduct(axis,view);
            if(across.MagnitudeSqr()<.001f)across=right;
            else across.Normalise();
            // Bend each lobe along its own recent trajectory. The tail
            // trails behind the leading edge when the flow turns.
            auto trail=p.tail-p.pos;
            trail-=view*DotProduct(trail,view);
            const auto y=axis*(radius+.105f*std::min(4.f,speed));
            const auto bend=trail-axis*DotProduct(trail,axis);
            const auto curve=bend*(.35f/(.25f+bend.Magnitude()));
            const auto x=across*radius;
            const auto rgb=pixel_fire::FireColour(.12f+.85f*t,std::max(0.f,1.f-3.4f*t));
            const auto centre=p.pos-batch.origin;
            const auto colour=CVector(rgb.red,rgb.green*.92f,rgb.blue)*gain;
            // An ellipsoidal kernel per parcel. Its footprint is the
            // native flame raster, with zero energy along the boundary.
            FireVertex vertices[9];
            for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
                const auto k=4+3*j+i;
                vertices[k]={centre+x*(i*(1.f-.22f*j))+y*float(j)+curve*float(j*j),k==4?colour:CVector(0,0,0),
                             .5f+.49f*i,.51f-.48f*j};
            }
            // Only triangles incident to the luminous centre contribute.
            // Retain their original order, including for clipped parcels.
            static constexpr RwImVertexIndex order[]={3,1,4,1,2,4,4,2,5,3,4,6,6,4,7,4,5,7};
            if(p.vehicle!=previousId){
                previousId=p.vehicle;
                cached=nullptr;
                if(previousId>=0)for(const auto& lid:lids)
                    if(lid.valid && lid.id==previousId && CTimer::GetFrameCounter()-lid.frame<=1 &&
                       !lid.covers.empty()){cached=&lid;break;}
            }
            if(cached){
                for(auto& v:vertices)v.position+=batch.origin;
                const auto eye=batch.origin;
                batch.origin=cached->exit;
                batch.draw(cached->covers,vertices,std::size(vertices),order,int(std::size(order)));
                batch.origin=eye;
            }else{
                for(size_t k=0;k<std::size(order);k+=3)
                    batch.submit({{vertices[order[k]],vertices[order[k+1]],vertices[order[k+2]]}});
            }
        }
    }
};

// All fire uses one textured, world-space flame. Emitters supply a root,
// size and motion. A covered root also supplies the path to free air.
struct FlameInput {
    CVector root,drift;
    float height,radius,phase,energy;
};
void DrawFlame(FireBatch& batch,const FlameInput& fire,const Lid* lid=nullptr,const Stream* stream=nullptr)
{
    if(fire.energy<=.004f || fire.radius<=0 || fire.height<=0)return;
    const auto eye=TheCamera.GetPosition()-fire.root;
    auto side=CrossProduct(CVector(0,0,1),eye);
    if(side.MagnitudeSqr()<.0001f)side=TheCamera.GetRight();
    side.Normalise();
    const float above=std::clamp((std::abs(eye.z)/std::max(.01f,eye.Magnitude())-.48f)*1.92f,0.f,1.f);
    // Reveal the width of the same volume when looking down its axis.
    const CVector depth=CrossProduct(CVector(0,0,1),side);
    const auto start=stream?stream->escape:fire.root;
    const bool guided=stream && stream->path.covered;
    // A tall opening leaves room for combustion below the cover. The
    // texture advances with vertical travel, not the length of the detour.
    const float gap=guided?std::max(0.f,stream->path.ceiling[0]):0.f;
    const float clearance=pixel_fire::UnderPanel(gap);
    const float under=clearance*gap/(gap+fire.height);
    const int extra=clearance>0.f?8:0;
    constexpr int cols=5,rows=10;
    FireVertex vertices[(rows+8)*cols];
    RwImVertexIndex indices[(rows+7)*(cols-1)*6];
    int count=0;
    const auto up=CVector(0,0,1);
    auto rise=up*fire.height+fire.drift;
    CVector hit,normal;
    if(Surface(start,start+rise,hit,normal)){
        const auto rest=start+rise-hit;
        rise=hit-start+normal*.015f+(rest-normal*DotProduct(normal,rest));
    }
    // Sample along the rise, leaving the foot locked to the actual
    // opening. Nearby tongues ride the same updraft and pull together.
    const auto mid=thermalAir.sample(start+rise*.42f);
    const auto high=thermalAir.sample(start+rise*.89f);
    const auto curl=[](pixel_fire::Flow v){
        return CVector(v.x,v.y,v.z*.26f)*(.41f/(1.f+.25f*std::abs(v.z)));
    };
    const auto middle=curl(mid),tip=curl(high);
    if(batch.haze)batch.haze->add(start+rise*.83f+tip*.7f,fire.radius*1.25f,
                                    fire.height*.94f,fire.energy);
    // Keep the first black row as the interpolation endpoint. The
    // remaining rows have zero energy under the additive blend.
    constexpr int visibleRows=pixel_fire::AttachedRows(rows);
    for(int row=0;row<visibleRows+extra;++row){
        const float h=float(std::max(0,row-extra))/(rows-1);
        const float s=extra?std::min(1.f,float(row)/extra):1.f;
        const float lift=std::min(1.f,s*2.f);
        const float uv=pixel_fire::TextureHeight(guided,under,lift,s,h);
        const auto fold=pixel_fire::FlameFold(uv,fire.phase);
        auto centre=start+rise*h+(middle*(2.f*(1.f-h))+tip*h)*(h*std::min(1.f,fire.height));
        const float local=mid.heat*(1.f-h)+high.heat*h;
        // The connected foot feeds the moving combustion volume.
        // Transfer brightness to it above the opening.
        float heat=fold.energy*(.91f+.25f*std::min(1.f,local));
        heat*=pixel_fire::AttachedEnergy(h);
        float width=fire.radius*fold.width;
        if(guided && row<extra){
            const auto& path=stream->path;
            const float along=std::max(0.f,s*2.f-1.f)*(path.covered-.5f);
            const int k=std::min(int(along),path.covered-1);
            const float z=path.ceiling[k];
            const float next=k+1<path.covered?path.ceiling[k+1]:z;
            centre=fire.root+stream->along*(along*path.step)
                +lid->up*((z+(next-z)*(along-k))*lift);
            // Only turn parallel to the rim at the actual restriction.
            // Inside an open bay the rising flame keeps its full section
            // and bends into the shared updraft before reaching the panel.
            const float room=clearance*(1.f-s*s);
            const float arch=4.f*lift*(1.f-lift)*room;
            centre+=(middle+side*(fold.sway*fire.radius))*arch;
            width*=.55f+.61f*room;
            heat*=clearance*(1.10f-.14f*s);
        }
        // Spread only on the free side of the opening. Billows expand
        // once they have cleared the panel, including from above.
        const float free=guided?std::min(1.f,h*3.4f):1.f;
        if(guided && row>=extra){
            // A narrow seam should glow continuously, without exposing
            // the square ends of the triangles running beneath the lid.
            heat*=.86f+.14f*free;
            width*=.68f+.32f*free;
        }
        centre+=side*(fold.sway*fire.radius*free)+depth*(above*fire.radius*(h-.32f)*1.8f*free);
        if(guided)centre+=stream->direction*(free*.14f);
        for(int col=0;col<cols;++col){
            const float x=.5f*col-1.f;
            const float mask=(1.f-x*x)*(1.f-x*x);
            const float core=pixel_fire::CoreMask(uv,x);
            const auto colour=pixel_fire::FireColour(uv,core);
            const float light=fire.energy*heat*mask;
            const auto channel=[&](float v){return std::min(255.f,v*light);};
            const CVector rgb(channel(colour.red),channel(colour.green),channel(colour.blue*(1.12f+.92f*core)));
            auto delta=side*(width*x);
            if(guided){
                // The lower cross-section follows the seam. Both edges
                // rotate into the view-facing section as the gas rises.
                const float along=DotProduct(delta,stream->direction);
                const float restriction=row<extra?std::max(0.f,2.f*s-1.f):1.f-free;
                delta-=stream->direction*(along*restriction);
            }
            const auto point=centre+delta;
            const int index=row*cols+col;
            vertices[index]={point,rgb,.5f+.5f*x,.94f-.92f*uv};
            if(row && col)for(int j:{index-cols-1,index-cols,index-1,index-1,index-cols,index})
                indices[count++]=RwImVertexIndex(j);
        }
    }
    if(lid && !lid->covers.empty())batch.draw(lid->covers,vertices,(visibleRows+extra)*cols,indices,count);
    else{
        for(int i=0;i<(visibleRows+extra)*cols;++i)vertices[i].position-=batch.origin;
        for(int i=0;i<count;i+=3)
            batch.submit({{vertices[indices[i]],vertices[indices[i+1]],vertices[indices[i+2]]}});
    }
}

CVector FlameWind(const CVector& point)
{
    CVector wind(0,0,0);
#ifdef RW_D3D9
    Re3PixelAirVelocity(&point,wind);
#endif
    return wind;
}

// Every fire feeds free air through the same bounded plume and attached
// flame. A panel moves the release point but keeps the root under the lid.
struct FlameRelease {
    CVector point,wind,momentum;
    float radius,height,heat;
};
void SubmitFlame(FireBatch& batch,const FlameInput& fire,const FlameRelease& out,
                 const Lid* lid=nullptr,const Stream* stream=nullptr)
{
    if(batch.plume && out.heat>0)
        batch.plume->inject(out.point,out.wind,out.momentum,out.radius,out.height,out.heat,lid?lid->id:-1);
    DrawFlame(batch,fire,lid,stream);
}

void EmitEngine(FireBatch& batch,const Lid& lid,uint32 now)
{
    if((TheCamera.GetPosition()-lid.exit).MagnitudeSqr()>85.f*85.f)return;
    const auto wind=FlameWind(lid.exit);
    const auto relative=wind-lid.motion;
    const auto bend=relative*(.22f/(1.f+.17f*relative.Magnitude()));
    const auto forward=CrossProduct(lid.up,lid.across);
    const float time=float(now%64000)*.0081f+float(lid.id%127);
    const float burst=pixel_fire::Ignition(now-lid.ignition.start);
    for(size_t i=0;i<lid.streams.size();++i){
        const auto& stream=lid.streams[i];
        const auto offset=stream.root-lid.exit;
        const auto flame=pixel_fire::DancingFlame(time,i,DotProduct(offset,lid.across),DotProduct(offset,forward));
        const float run=stream.path.step*stream.path.covered;
        const float gap=stream.path.covered?std::max(0.f,stream.path.ceiling[0]):0.f;
        const float exposure=pixel_fire::UnderPanel(gap);
        const float front=std::max(0.f,DotProduct(stream.direction,forward)*lid.freeEdge);
        const float vent=stream.path.covered?.82f+.18f*std::max(front,exposure):1.f;
        const float height=std::max(.22f,(flame.height*1.32f*vent+.42f*burst-gap*.72f)/(1.f+run*1.15f));
        const float flow=std::min(stream.weight*pixel_fire::Directions,1.65f);
        const auto drift=bend*height+stream.direction*(.08f*std::sin(flame.phase)+burst*.36f);
        const auto momentum=lid.motion+stream.direction*(.5f+.95f*burst);
        // Attenuate overlapping exits at the rim.
        const float heat=flow*vent*flame.heat*(.108f+.045f*burst)/(1.f+run*1.9f+gap*1.45f);
        SubmitFlame(batch,{stream.root,drift,height,flame.width*(1.06f+.32f*burst),
                           flame.phase,vent*flow*flame.heat*(.36f+.25f*burst)},
                    {stream.escape,wind,momentum,flame.width*.81f,height,heat},&lid,&stream);
    }
}

void EmitParticle(FireBatch& batch,const CParticle& p,int life,uint32 now,float gain,int blastFrames=0)
{
    const auto source=FireSource(p);
    if(source==Source::Bay || !p.m_nAlpha || p.m_fSize<=0)return;
    CVector screen;
    float w,h;
    if(!CSprite::CalcScreenCoors(p.m_vecPosition,&screen,&w,&h,true))return;
    if(blastFrames){
        // Native simulation owns expansion, frame cadence, lifespan and damage.
        // Match the broad front to its animated texture, then roll the crest up.
        const float t=float(p.m_nCurrentFrame)/blastFrames;
        const auto shape=pixel_fire::Blast(t,p.m_fSize,p.m_nAlpha*p.m_nColorIntensity/65025.f);
        const auto wind=FlameWind(p.m_vecPosition);
        const float phase=FireSlot(p)*2.39996f+float(now-FireBirth(p))*.008f;
        // A grenade's sprite centre is often on the pavement. If the
        // rising front starts below it the surface trace flattens the blast.
        auto root=p.m_vecPosition+CVector(0,0,shape.lift-shape.height*.29f);
        CVector hit,normal;
        if(Surface(p.m_vecPosition+CVector(0,0,.46f),root,hit,normal) && normal.z>.45f)
            root=hit+normal*.018f;
        SubmitFlame(batch,{root,wind*(.06f*t)+p.m_vecVelocity*2.f,shape.height,shape.radius,phase,shape.energy},
                    {root+CVector(0,0,.14f*shape.height),wind,p.m_vecVelocity*10.f+CVector(0,0,.68f),
                     std::min(1.65f,.67f*shape.radius),shape.height,t<.82f?shape.energy*.42f:0.f});
        return;
    }
    const auto flame=pixel_fire::Shape(now,p.m_nTimeWhenWillBeDestroyed,life,p.m_nColorIntensity);
    const float phase=float(now-FireBirth(p))*.011f+float(FireSlot(p)%83)*2.399963f;
    const auto tune=pixel_fire::Tune(source);
    const float size=p.m_fSize;
    const float height=size*flame.height*tune.height;
    const float radius=size*flame.width*tune.radius;
    const float energy=gain*flame.heat*tune.energy;
    const auto wind=FlameWind(p.m_vecPosition);
    auto drift=wind*(.083f*height);
    drift+=TheCamera.GetRight()*(flame.lean*size);
    // Do not trace up from below the road. Native ground fires can
    // start right on that plane, and a downward extension would hit
    // its underside and turn the entire flame flat.
    auto root=p.m_vecPosition-CVector(0,0,height*tune.baseDrop);
    CVector hit,normal;
    if(Surface(p.m_vecPosition+CVector(0,0,.09f),root,hit,normal) && normal.z>.45f)
        root=hit+normal*.012f;
    const bool feed=tune.stride && (tune.stride==1 || FireSlot(p)%tune.stride==0);
    SubmitFlame(batch,{root,drift,height,radius,phase,energy},
                {p.m_vecPosition,wind,p.m_vecVelocity*tune.momentum,std::min(.51f,radius*.58f),
                 height*.92f,feed?energy*tune.plumeHeat:0.f});
}

// A bounded visual pool. World positions survive the source particle,
// while the shared air and surface queries bend and stop the trails.
struct Ember {
    CVector point,velocity;
    float remaining=0,life=0,size=0;
};
void Crackle(uint32 now)
{
    static std::array<Ember,160> sparks{};
    static uint32 previous=0;
    if(now-previous>500){
        for(auto& spark:sparks)spark.remaining=0;
        previous=now;
    }
    const float dt=(now-previous)*.001f;
    const auto spawn=[](const CVector& p,const CVector& velocity,unsigned seed,float burst){
        if((p-TheCamera.GetPosition()).MagnitudeSqr()>42.f*42.f)return;
        for(auto& e:sparks)if(e.remaining<=0){
            const auto v=pixel_fire::Scatter(seed,burst);
            e={p,velocity+CVector(v.x,v.y,v.z),v.life,v.life,v.width};
            break;
        }
    };
    if(now!=previous){
        for(const auto& lid:lids){
            if(!lid.valid || !lid.burning || CTimer::GetFrameCounter()-lid.frame>1)continue;
            const auto age=now-lid.ignition.start;
            const unsigned start=age<now-previous?0:age-(now-previous);
            const int count=pixel_fire::Cinders(age)-pixel_fire::Cinders(start);
            for(int i=0;i<count;++i){
                const unsigned seed=unsigned(lid.id)*37u+pixel_fire::Cinders(start)+i;
                const auto& stream=SmokePath(lid,seed);
                const float blast=age<175?1.f:0.f;
                spawn(stream.escape,lid.motion+stream.direction*(.37f+1.6f*blast),seed,blast);
            }
        }
        for(int type=0;type<MAX_PARTICLES;++type){
            const auto& system=mod_ParticleSystemManager.m_aParticles[type];
            if(!system.m_pParticles)continue;
            const int kind=Re3PixelParticleKind(type);
            if((kind!=SustainedFlame && kind!=BlastFront) || !Re3PixelDeferFlame(type))continue;
            for(auto* p=system.m_pParticles;p;p=p->m_pNext){
                const unsigned age=now-FireBirth(*p),seed=FireSlot(*p)*17u+FireBirth(*p);
                // Release once as the tongue rises clear of the ground.
                if(age<46 || age-46>=now-previous || FireSource(*p)==Source::Bay || !p->m_nAlpha)continue;
                const bool jet=type==PARTICLE_FIREBALL;
                if(jet && seed%5)continue;
                const auto point=p->m_vecPosition+CVector(0,0,jet?0.f:.16f);
                spawn(point,p->m_vecVelocity*(jet?20.f:6.f),seed,kind==BlastFront?1.f:0.f);
                if(!jet)spawn(point,p->m_vecVelocity*5.f,seed+157u,0);
            }
        }
    }
    previous=now;
    FireBatch batch;
    batch.origin=TheCamera.GetPosition();
    for(auto& e:sparks){
        if(e.remaining<=0)continue;
        if(dt>0){
            e.remaining-=dt;
            if(e.remaining<=0)continue;
            CVector air(0,0,0);
#ifdef RW_D3D9
            Re3PixelAirVelocity(&e.point,air);
#endif
            const auto flow=thermalAir.sample(e.point);
            air+=CVector(flow.x,flow.y,flow.z);
            const float drag=1.f-std::exp(-dt*2.f);
            e.velocity+=(air-e.velocity)*drag;
            e.velocity.z-=dt*1.1f;
            const auto next=e.point+e.velocity*dt;
            CVector hit,normal;
            if(Surface(e.point,next,hit,normal)){e.remaining=0;continue;}
            e.point=next;
        }
        const float t=e.remaining/e.life;
        const auto tip=e.point-batch.origin;
        auto side=CrossProduct(tip,e.velocity);
        if(side.MagnitudeSqr()<.00001f)continue;
        side.Normalise();
        const auto tail=e.velocity*std::min(.017f,e.life-e.remaining);
        const auto mid=tip-tail*.36f;
        const auto edge=side*e.size*(.6f+.4f*t);
        const auto colour=CVector(255,75+160*t,10+117*t*t)*std::min(1.f,t*4.f);
        const FireVertex a{tip,colour,0,0},b{mid-edge,colour*.82f,0,0},
                         c{mid+edge,colour*.82f,0,0},d{tip-tail,CVector(0,0,0),0,0};
        batch.submit({{a,b,c}});
        batch.submit({{c,b,d}});
    }
    // Each spark contributes at most six vertices, so this batch never
    // needs a mid-loop flush. Leave render state untouched when idle.
    static_assert(6*sparks.size()<=std::size(batch.vertices));
    if(batch.count)WithFlareState(nullptr,[&]{batch.flush();});
}
}
void Re3PixelRenderFlames()
{
    if(!Re3PixelParticleKind(PARTICLE_FLAME)){
        ReleaseHeatScene();
        return;
    }
    const auto now=CTimer::GetTimeInMilliseconds();
    HeatHaze haze;
    static std::array<FirePlume,3> plumes;
    for(auto& plume:plumes)plume.advance(now);
    for(int type=0;type<MAX_PARTICLES;++type){
        const auto& system=mod_ParticleSystemManager.m_aParticles[type];
        const int kind=Re3PixelParticleKind(type);
        if(kind!=SustainedFlame && !system.m_pParticles)continue;
        if(!Re3PixelDeferFlame(type))continue;
        if(kind==FlashFlame){
            // A shot already supplies a line of live samples along the barrel.
            // Reuse the fluid mesh and local air without a lingering plume.
            WithFlareState(gpFlame5Tex->raster,[&]{
                FireBatch batch;
                batch.haze=&haze;
                batch.origin=TheCamera.GetPosition();
                // Native intensity and alpha already fade each flash. The
                // interpolated render clock can overshoot a 25 ms shot
                // before its first draw, so sample its initial flame shape.
                for(auto* p=system.m_pParticles;p;p=p->m_pNext)
                    EmitParticle(batch,*p,system.m_nLifeSpan,FireBirth(*p),p->m_nAlpha/255.f);
                batch.flush();
            });
            continue;
        }
        if(kind==BlastFront){
            // Group additive draws by the original raster, without replaying
            // the stock sprite or maintaining a second animation clock.
            const int last=system.m_nFinalAnimationFrame;
            for(int frame=0;frame<=last;frame++){
                auto* first=system.m_pParticles;
                while(first && std::min(int(first->m_nCurrentFrame),last)!=frame)first=first->m_pNext;
                if(!first)continue;
                WithFlareState(system.m_ppRaster[frame],[&]{
                    FireBatch batch;
                    batch.haze=&haze;
                    // Continue into the ordinary sustained flame plume after
                    // the animated front expires, even when its slot is reused.
                    batch.plume=&plumes[1];
                    batch.origin=TheCamera.GetPosition();
                    for(auto* q=first;q;q=q->m_pNext)if(std::min(int(q->m_nCurrentFrame),last)==frame)
                        EmitParticle(batch,*q,system.m_nLifeSpan,now,1.f,std::max(1,last));
                    batch.flush();
                });
            }
            continue;
        }
        // Preserve the engine plume shared with blast remnants even when
        // a provider changes its selected particle types between frames.
        auto& plume=plumes[type==PARTICLE_CARFLAME?1:type==PARTICLE_FIREBALL?2:0];
        if(!system.m_pParticles && !plume.used){
            if(type!=PARTICLE_CARFLAME)continue;
            bool burning=false;
            for(const auto& lid:lids)
                if(lid.valid && lid.burning && CTimer::GetFrameCounter()-lid.frame<=1){burning=true;break;}
            if(!burning)continue;
        }
        WithFlareState(*system.m_ppRaster,[&]{
            FireBatch batch;
            batch.haze=&haze;
            batch.plume=&plume;
            if(type==PARTICLE_CARFLAME){
                for(const auto& lid:lids){
                    if(!lid.valid || !lid.burning || CTimer::GetFrameCounter()-lid.frame>1)continue;
                    batch.origin=lid.exit;
                    EmitEngine(batch,lid,now);
                }
            }
            batch.origin=TheCamera.GetPosition();
            for(auto* p=system.m_pParticles;p;p=p->m_pNext)
                EmitParticle(batch,*p,system.m_nLifeSpan,now,1.f);
            plume.draw(batch);
            batch.flush();
        });
    }
    haze.render(now);
    Crackle(now);
}
