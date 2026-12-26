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
#include "World.h"
#include "PointLights.h"
#include "PixelHost.h"
#include "PixelFire.h"
#include "Sprite.h"
#include "Shadows.h"
#include "Coronas.h"
#include "Explosion.h"
#include "Vehicle.h"
#include "ColModel.h"
#include "ModelIndices.h"
#include <array>
#include <map>
#include <cmath>
#include <algorithm>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
uint64_t Re3MenuCopyRasterImage(RwRaster*,Re3MenuImage*);
extern RwTexture* gpFlame5Tex;
static_assert(MAX_PARTICLES==RE3_P_COUNT && NUM_EXPLOSIONS==48,"Pinned particle/explosion domain differs");
static_assert(PARTICLE_EXHAUST_FUMES==RE3_P_EXHAUST && PARTICLE_FIREBALL_SMOKE==RE3_P_FIREBALL_SMOKE && PARTICLE_HELI_DUST==RE3_P_HELI_DUST,"Pinned particle IDs differ");
namespace {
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
namespace {
using pixel_fire::Source;
void JetLights();
}

void Gta2kPrepareReferenceFireParticle(tParticleType type,CParticle* p){
    // Reset on every native pool allocation, including reuse after reload.
    FireSource(*p) = type == PARTICLE_FIREBALL ? Source::Jet : Source::Open;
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

bool Re3PixelFireParticle(CParticle* p, bool vehicle, bool pool)
{
    if (!p) return false;
    FireSource(*p) = vehicle ? Source::Engine : pool ? Source::Pool : Source::Open;
    if (pool && Re3PixelUsesSurface() && !Gta2kReferenceFireProfile(PARTICLE_CARFLAME)) {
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

void Re3PixelDrawGas()
{
    // The tinted STEAM2 bank used by the GTA 2000 gas cloud. Draw directly
    // from live flame positions to avoid allocating a second particle stream.
    const auto& steam = mod_ParticleSystemManager.m_aParticles[PARTICLE_STEAM2];
    if (!steam.m_ppRaster || !*steam.m_ppRaster || !Re3PixelUsesSurface()) return;
    bool bound = false;
    for (const auto type : {PARTICLE_FIREBALL, PARTICLE_CARFLAME}) {
        if (Gta2kReferenceFireProfile(type)) continue;
        for (auto* p = mod_ParticleSystemManager.m_aParticles[type].m_pParticles; p; p = p->m_pNext) {
            const auto source = FireSource(*p);
            if (source != Source::Engine && source != Source::Jet) continue;
            const bool jet = source == Source::Jet;
            const float heat = p->m_nColorIntensity * p->m_nAlpha / 65025.f;
            // Render the cooler boundary above the stream. The hue fades
            // from warm vapour into soot as the centre loses intensity.
            const float age = 1.f - heat;
            const int alpha = int((jet ? 92.f : 68.f) * heat * (.5f + age));
            if (!alpha || p->m_fSize <= 0) continue;
            CVector screen;
            float w,h;
            const float lift = jet ? 3.2f*age*age : 1.65f*age;
            const CVector centre = p->m_vecPosition + CVector(0,0,lift);
            if (!CSprite::CalcScreenCoors(centre,&screen,&w,&h,true)) continue;
            if (!bound) {
                RwRenderStateSet(rwRENDERSTATETEXTURERASTER, *steam.m_ppRaster);
                bound = true;
            }
            const float radius = p->m_fSize * (jet ? 1.74f : 1.23f) + .09f;
            CSprite::RenderBufferedOneXLUSprite(screen.x,screen.y,screen.z,
                radius*w,radius*h,
                uint8(30 + (jet ? 202 : 132)*heat*heat),
                uint8(26 + (jet ? 125 : 66)*heat*heat),uint8(26 + 40*heat),
                255,1.f/screen.z,uint8(alpha));
        }
    }
    if (bound) CSprite::FlushSpriteBuffer();
}

void Re3PixelDrawFlame(const CParticle& p, int life, const CVector& screen, float w, float h)
{
    const auto flame = pixel_fire::Shape(CTimer::GetTimeInMilliseconds(),
        p.m_nTimeWhenWillBeDestroyed, life, p.m_nColorIntensity);
    const auto source = FireSource(p);
    const bool pool = source == Source::Pool, engine = source == Source::Engine;
    const float x = w * p.m_fSize * (pool ? 1.27f : engine ? .73f : 1.f);
    const float y = h * p.m_fSize * (pool ? .94f : engine ? 1.44f : 1.f);
    const float f = flame.heat;
    if (source == Source::Jet) {
        // Keep the native flame5 texture on the moving, expanding stream.
        CSprite::RenderBufferedOneXLUSprite(screen.x,screen.y,screen.z,x,y*(.48f+.55f*flame.height),
            255, uint8(60+103*f*f), uint8(14+132*f*f*f*f), int16(196*f), 1.f/screen.z, p.m_nAlpha);
        // A thin pale core follows the youngest part of the jet, even as the
        // live particles expand, turn and cool. Keep the same bound raster.
        if (f > .74f)
            CSprite::RenderBufferedOneXLUSprite(screen.x, screen.y, screen.z,
                .52f*x,.52f*y,255,218,162,int16(840*(f-.74f)),1.f/screen.z,p.m_nAlpha);
        return;
    }
    // The particle renderer already selected the current flame raster and
    // additive blend. Reuse its batch, depth and UVs for both tongues.
    const auto tongue = [&](float offset, float width, float height, float tilt, float gain) {
        CSprite::RenderBufferedOneXLUSprite_Rotate_2Colours(
            screen.x + offset*x, screen.y - (.48f*height - .19f)*y, screen.z,
            width*x, height*y, uint8(255*gain), uint8((engine ? 153 : 195)*gain), uint8(76*gain),
            uint8(228*gain), uint8(42*gain), uint8(5*gain), 0.f, 1.f, 1.f/screen.z, tilt, p.m_nAlpha);
    };
    tongue(.14f+flame.lean, .63f*flame.width, flame.height, .1f+flame.lean, .92f*f);
    tongue(-.28f-.6f*flame.lean, .53f*flame.width, 1.29f-.72f*flame.height, -.21f-flame.lean, .82f*f);
    CSprite::RenderBufferedOneXLUSprite(screen.x, screen.y-.12f*y, screen.z,
        1.21f*x, 1.12f*y, 255, 80, 14, int16(42*f), 1.f/screen.z, p.m_nAlpha);
}

bool Re3PixelDeferJet()
{
    const auto& jet = mod_ParticleSystemManager.m_aParticles[PARTICLE_FIREBALL];
    return jet.m_pParticles && jet.m_ppRaster && *jet.m_ppRaster &&
        !jet.m_nFinalAnimationFrame && !(jet.Flags & (DRAW_OPAQUE | DRAW_DARK | DRAWTOP2D)) &&
        Re3PixelUsesSurface() && !Gta2kReferenceFireProfile(PARTICLE_FIREBALL);
}

void Re3PixelRenderJet()
{
    if (!Re3PixelDeferJet()) return;
    const auto& jet = mod_ParticleSystemManager.m_aParticles[PARTICLE_FIREBALL];
    // Keep scene depth testing for the hot core, with the cooler vapour
    // still participating in the normal particle and weather passes.
    WithFlareState(*jet.m_ppRaster, [&] {
        CSprite::InitSpriteBuffer2D();
        for (auto* p = jet.m_pParticles; p; p = p->m_pNext) {
            CVector screen;
            float w,h;
            if (p->m_nAlpha && CSprite::CalcScreenCoors(p->m_vecPosition,&screen,&w,&h,true))
                Re3PixelDrawFlame(*p, jet.m_nLifeSpan, screen, w, h);
        }
        CSprite::FlushSpriteBuffer();
    });
}
