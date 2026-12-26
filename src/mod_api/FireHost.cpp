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
#include "PixelService.h"
#include "PixelFire.h"
#include "Sprite.h"
#include "Shadows.h"
#include "Coronas.h"
#include "Explosion.h"
#include "Vehicle.h"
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
unsigned FireSlot(const CParticle&);
uint32& FireBirth(const CParticle&);
namespace {
using pixel_fire::Source;
void JetLights();
}

void Gta2kPrepareReferenceFireParticle(tParticleType type,CParticle* p){
    // Reset on every native pool allocation, including reuse after reload.
    FireBirth(*p) = CTimer::GetTimeInMilliseconds();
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

bool Re3PixelFireParticle(CParticle* p, bool vehicle, bool pool, bool bay)
{
    if (!p) return false;
    FireSource(*p) = bay ? Source::Bay : vehicle ? Source::Engine : pool ? Source::Pool : Source::Open;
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

namespace {
// Vehicle collision models do not follow the animated bonnet. Retain the
// current finite panel separately, using values only (no pooled pointers).
struct PanelFace {
    CVector a,ab,ac;
};
struct Lid {
    CVector bay,exit,across,outward,motion;
    pixel_fire::Vent flow;
    bool burning;
    std::vector<PanelFace> faces;
    uint32 frame;
    int id;
    bool valid;
};
std::array<Lid,64> lids{};
void RecordLid(CVehicle& car,Re3EngineOutlet& result,bool burning,const CVector& outward,
               pixel_fire::Vent flow,RpGeometry* g=nullptr,RwFrame* frame=nullptr)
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
    if(!burning && slot->valid && slot->id==id && slot->frame==now && slot->burning)return;
    slot->id=id;
    slot->frame=now;
    slot->valid=true;
    slot->burning=burning;
    slot->flow=flow;
    slot->exit=result.exit;
    slot->bay=result.light;
    slot->outward=outward;
    slot->across=car.GetRight();
    slot->motion=car.GetMoveSpeed()*50.f;
    slot->faces.clear();
    if(!g || !frame)return;
    const auto* tris=RpGeometryGetTriangles(g);
    if(!tris)return;
    const auto* v=RpMorphTargetGetVertices(RpGeometryGetMorphTarget(g,0));
    const auto pose=car.GetMatrix()*CMatrix(RwFrameGetMatrix(frame));
    for(int i=0;i<RpGeometryGetNumTriangles(g);++i){
        const auto* k=tris[i].v;
        const auto a=pose*CVector(v[k[0]]);
        slot->faces.push_back({a,pose*CVector(v[k[1]])-a,pose*CVector(v[k[2]])-a});
    }
}

// Read the engine-top material in chassis space. A local anchor survives
// door removal and animation. Cache values only, never streamed geometry.
bool EngineDeck(CVehicle& car,CVector& centre)
{
    if(!car.m_rwObject || RwObjectGetType(car.m_rwObject)!=rpCLUMP)return false;
    struct Deck { int model=-1; CVector position; float area=0; };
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
                p*=1.f/area;
                for(auto* f=RpAtomicGetFrame(part);f && RwFrameGetParent(f);f=RwFrameGetParent(f))
                    p=CMatrix(RwFrameGetMatrix(f))*p;
                out.position=p;
                out.area=area;
            }
            return part;
        },&deck);
    }
    if(deck.area<=0)return false;
    centre=deck.position;
    return true;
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

uint32_t Re3PixelTrace(const float from[3],const float to[3],float result[6])
{
    CVector hit,n;
    if(!Surface(CVector(from[0],from[1],from[2]),CVector(to[0],to[1],to[2]),hit,n))return 0;
    result[0]=hit.x;result[1]=hit.y;result[2]=hit.z;
    result[3]=n.x;result[4]=n.y;result[5]=n.z;
    return 1;
}

Re3EngineOutlet Re3PixelEngineOutlet(CVehicle* vehicle,const CVector& fallback,bool burning)
{
    Re3EngineOutlet result{fallback,fallback,1.f,false};
    if (!vehicle || !Re3PixelUsesSurface() || Gta2kReferenceFireProfile(PARTICLE_CARFLAME))
        return result;
    const auto model=vehicle->GetModelIndex();
    CVector deck(0,0,0);
    const bool marked=EngineDeck(*vehicle,deck);
    const auto exposed=[&](CVector point) {
        result.light=vehicle->GetMatrix()*point;
        result.exit=result.light+vehicle->GetUp()*.12f;
        result.panel=true;
        RecordLid(*vehicle,result,burning,CVector(0,0,0),pixel_fire::VentFlow(1,0));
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
    if(!vehicle->IsCar())return marked?exposed(deck):result;
    auto& car=*static_cast<CAutomobile*>(vehicle);
    // Original BF Injection damage-smoke mount, shared with ignition.
    if(model==MI_BFINJECT)return exposed(CVector(.3f,-1.5f,.05f));
    if(model==MI_DODO && car.m_aCarNodes[CAR_WINDSCREEN])
        return exposed(CVector(RwFrameGetMatrix(car.m_aCarNodes[CAR_WINDSCREEN])->pos)-CVector(0,.35f,0));
    const bool rearDeck=marked && deck.y<-.3f && car.m_aCarNodes[CAR_BOOT];
    const auto door=rearDeck?DOOR_BOOT:DOOR_BONNET;
    auto* frame=car.m_aCarNodes[rearDeck?CAR_BOOT:CAR_BONNET];
    if(!frame){
        if(marked)return exposed(deck);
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
    struct Panels { RpAtomic* visible=nullptr; RpAtomic* other=nullptr; } panels;
    RwFrameForAllObjects(frame, [](RwObject* obj,void* context) -> RwObject* {
        auto& found=*static_cast<Panels*>(context);
        auto* part=reinterpret_cast<RpAtomic*>(obj);
        if(RpAtomicGetFlags(part)&rpATOMICRENDER)found.visible=part;
        else found.other=part;
        return obj;
    }, &panels);
    auto* panel=panels.visible?panels.visible:panels.other;
    if (!panel) return marked?exposed(deck):result;
    auto* g = RpAtomicGetGeometry(panel);
    if (!g || RpGeometryGetNumVertices(g)<3) return result;
    const auto* v = RpMorphTargetGetVertices(RpGeometryGetMorphTarget(g,0));
    if (!v) return result;
    const auto pivot = RwFrameGetMatrix(frame)->pos;
    CMatrix pose(RwFrameGetMatrix(frame));
    float low=v[0].z;
    float left=v[0].x,right=left,rear=v[0].y,front=rear;
    for (int i=1;i<RpGeometryGetNumVertices(g);++i) {
        low=(std::min)(low,v[i].z);
        left=(std::min)(left,v[i].x); right=(std::max)(right,v[i].x);
        front=(std::max)(front,v[i].y); rear=(std::min)(rear,v[i].y);
    }
    const float width=right-left, length=front-rear;
    if (!(width>.32f && length>.24f && width<4.f && length<4.f)) return result;
    const bool missing=car.Damage.GetDoorStatus(door)==DOOR_STATUS_MISSING ||
                       !(RpAtomicGetFlags(panel)&rpATOMICRENDER);
    const float opening=missing ? 1.f : std::clamp(car.Doors[door].GetAngleOpenRatio(),0.f,1.f);
    // Compare the free rim in the intact and active meshes. A creased
    // corner can move both up and back even with a zero hinge angle.
    const bool reverse=std::abs(rear)>std::abs(front);
    const float sign=reverse?-1.f:1.f;
    if(!marked)deck=CVector(pivot.x+(left+right)*.5f,pivot.y+(front+rear)*.5f,pivot.z+low);
    const auto rim=[&](RpGeometry* mesh,float x,bool posed){
        const auto* points=RpMorphTargetGetVertices(RpGeometryGetMorphTarget(mesh,0));
        CVector edge(0,0,0);
        float best=-1.e6f;
        const auto consider=[&](const CVector& point){
            const auto q=posed?pose*point:CVector(pivot)+point;
            const float score=sign*q.y-2.f*std::abs(point.x-x);
            if(score>best){edge=q;best=score;}
        };
        for(int i=0;i<RpGeometryGetNumVertices(mesh);++i)consider(CVector(points[i]));
        // Intersect the actual triangle edges with a longitudinal slice.
        const auto* triangles=RpGeometryGetTriangles(mesh);
        if(triangles)for(int i=0;i<RpGeometryGetNumTriangles(mesh);++i){
            const auto* k=triangles[i].v;
            for(int j=0;j<3;++j){
                const CVector a(points[k[j]]),b(points[k[(j+1)%3]]);
                if((a.x<x)==(b.x<x))continue;
                consider(a+(b-a)*((x-a.x)/(b.x-a.x)));
            }
        }
        return edge;
    };
    float gap=0.f;
    float x=std::clamp(deck.x-pivot.x,left+.22f*width,right-.22f*width);
    const bool damaged=car.Damage.GetDoorStatus(door)!=DOOR_STATUS_OK && !missing;
    if(damaged && panels.other){
        auto* intact=RpAtomicGetGeometry(panels.other);
        if(intact && RpGeometryGetNumVertices(intact)>2 &&
           RpMorphTargetGetVertices(RpGeometryGetMorphTarget(intact,0))){
            // Bias nearly equal openings toward the engine rather than
            // flipping between unrelated edges as the hinge moves.
            float best=0;
            for(int i=1;i<=7;++i){
                const float sample=left+width*(i/8.f);
                const auto closed=rim(intact,sample,false);
                const auto bent=rim(g,sample,false);
                const float size=pixel_fire::Gap(sign*(closed.y-bent.y),bent.z-closed.z);
                const float score=size-.15f*std::abs(pivot.x+sample-deck.x);
                if(score>best){best=score;gap=size;x=sample;}
            }
        }
    }
    const auto flow=pixel_fire::VentFlow(opening,gap);
    const auto lip=rim(g,x,true);
    // Keep the flame foot on the engine side of the grille as the lid
    // rises. Once the opening clears the engine the same foot is used
    // whether the panel is fully raised or detached.
    const float clear=std::clamp(opening*1.35f,0.f,1.f);
    const float freeY=lip.y+sign*.026f;
    const float deckZ=deck.z+.07f;
    const float seamZ=(std::min)(lip.z+.016f,deckZ);
    const auto vent=missing?deck+CVector(0,0,.07f):
        CVector(pivot.x+x+(deck.x-pivot.x-x)*clear,
                deck.y+sign*(std::max)(0.f,sign*(freeY-deck.y)),
                seamZ+clear*(deckZ-seamZ));
    result.exit=car.GetMatrix()*vent;
    result.light=car.GetMatrix()*(deck+(vent-deck)*.42f+CVector(0,0,.08f));
    result.aperture=.22f+.78f*flow.exposure;
    result.panel=true;
    RecordLid(car,result,burning,car.GetForward()*(sign*(1.f-clear)),flow,missing?nullptr:g,frame);
    return result;
}

bool Re3PixelSmokeType(int type)
{
    switch (type) {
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
struct Vapour {
    CVector origin,momentum,detail;
    uint32 born;
    bool jet;
    float growth;
    bool active;
};
std::array<Vapour,RE3_PIXEL_VAPOUR> vapour{};
}
bool Re3PixelDrawClouds()
{
#ifdef RW_D3D9
    if (!Re3PixelUsesSurface()) return false;
    // The lists partition one pool. At most one volume per live slot,
    // including the hot boundary of the jet. Never allocate gameplay particles.
    static std::vector<Re3PixelPuff> clouds;
    clouds.clear();
    const auto now = CTimer::GetTimeInMilliseconds();
    // Shed ignited vapour from the moving stream. It must keep drifting
    // and cooling after the additive flame particle has been recycled.
    const auto nowSeconds=[](uint32 dt){return float(dt)*.001f;};
    static unsigned head=0;
    static uint32 previous=0;
    if(now-previous>500)for(auto& q:vapour)q.active=false;
    const float dt=nowSeconds(now-previous);
    const auto emit=[&](CVector pos,CVector velocity,bool jet,float growth){
        vapour[head]={pos,velocity,pos,now,jet,growth,true};
        head=(head+1)%unsigned(vapour.size());
    };
    unsigned bands=now/64!=previous/64?3u:0u;
    if(now/61!=previous/61){
        for(const auto& lid:lids){
            if(!lid.valid || !lid.burning || CTimer::GetFrameCounter()-lid.frame>1 ||
               (lid.exit-TheCamera.GetPosition()).MagnitudeSqr()>85.f*85.f)continue;
            const float roll=std::sin(float(now%65536)*.01438107f+float(lid.id%113));
            const auto outlet=lid.exit+lid.across*(lid.flow.width*.39f*roll);
            const auto velocity=lid.motion+lid.outward*.79f+lid.across*(roll*.59f)+
                                CVector(0,0,1.05f+1.5f*lid.flow.exposure);
            emit(outlet,velocity,false,1.44f+.25f*roll);
        }
    }
    previous=now;
    for (int type=0; type<MAX_PARTICLES; ++type) {
        const auto& system = mod_ParticleSystemManager.m_aParticles[type];
        const bool fire = type == PARTICLE_FIREBALL || type == PARTICLE_CARFLAME;
        if (!fire && !Re3PixelSmokeType(type)) continue;
        if (fire && Gta2kReferenceFireProfile(system.m_Type)) continue;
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
                const bool soot = type==PARTICLE_ENGINE_SMOKE || type==PARTICLE_ENGINE_SMOKE2 ||
                                  type==PARTICLE_CARFLAME_SMOKE || type==PARTICLE_FIREBALL_SMOKE;
                const float lift = soot ? age*1.35f : 0.f;
                const float radius = p->m_fSize*(soot ? 1.24f : 1.06f)+lift*.29f;
                const auto& c = p->m_Color;
                clouds.push_back({{pos.x,pos.y,pos.z+lift},radius,
                    {c.red/255.f,c.green/255.f,c.blue/255.f},
                    alpha*intensity*(soot ? 1.64f : .93f),age,0,FireSlot(*p),born});
            }
        }
    }
    for(unsigned i=0;i<vapour.size();++i){
        auto& q=vapour[i];
        if(!q.active)continue;
        const float age=(now-q.born)*.001f;
        if(age>=(q.jet?1.82f:2.55f)){q.active=false;continue;}
        const float swirl=std::sin(float(q.born%4096)*.02454f+age*4.f);
        const auto medium=pixel_fire::Cool(age,q.jet,q.growth);
        const auto pos=q.origin+q.momentum*((1.f-std::exp(-age*3.f))/3.f)+
                       CVector(.11f*swirl*age,0,(1.27f+.22f*swirl)*age);
        if(age>0 && dt>0){
            CVector air(0,0,0),hit,n;
            Re3PixelAirVelocity(&q.detail,air);
            auto goal=q.detail+(q.momentum*std::exp(-age*3.f)+
                CVector(.11f*swirl,0,1.27f+.22f*swirl)+air*(std::min)(.84f,age*2.7f))*dt;
            if(Surface(q.detail,goal,hit,n))goal+=n*(.055f-DotProduct(goal-hit,n));
            q.detail=goal;
        }
        clouds.push_back({{pos.x,pos.y,pos.z},medium.radius,
            {medium.red/255.f,medium.green/255.f,medium.blue/255.f},
            medium.density*.78f,age,medium.heat*.49f,RE3_PIXEL_PARTICLES+i,q.born});
    }
    return Re3PixelSmoke(clouds.data(),unsigned(clouds.size()));
#else
    return false;
#endif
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
    auto flame = pixel_fire::Shape(CTimer::GetTimeInMilliseconds(),
        p.m_nTimeWhenWillBeDestroyed, life, p.m_nColorIntensity);
    const auto source = FireSource(p);
    if(source==Source::Bay)return; // rendered as one continuous textured plume after weather
    const bool pool = source == Source::Pool, engine = source == Source::Engine;
    const float x = w * p.m_fSize * (pool ? 1.27f : engine ? .73f : 1.f);
    float y = h * p.m_fSize * (pool ? .94f : engine ? 1.44f : 1.f);
    CVector hit,normal;
    if (source != Source::Jet && Surface(p.m_vecPosition,p.m_vecPosition+CVector(0,0,2.4f*p.m_fSize),hit,normal))
        y=(std::min)(y,h*(std::max)(0.f,hit.z-p.m_vecPosition.z)*.58f);
    const float f = flame.heat;
    if (source == Source::Jet) {
        // Keep the native flame5 texture on the moving, expanding stream.
        CSprite::RenderBufferedOneXLUSprite(screen.x,screen.y,screen.z,x*.97f,y*(.39f+.42f*flame.height),
            255, uint8(60+103*f*f), uint8(14+132*f*f*f*f), int16(134*f*(.45f+.55f*f)), 1.f/screen.z, p.m_nAlpha);
        // A thin pale core follows the youngest part of the jet, even as the
        // live particles expand, turn and cool. Keep the same bound raster.
        if (f > .74f)
            CSprite::RenderBufferedOneXLUSprite(screen.x, screen.y, screen.z,
                .52f*x,.52f*y,255,218,162,int16(840*(f-.74f)),1.f/screen.z,p.m_nAlpha);
        return;
    }
#ifdef RW_D3D9
    CVector air;
    if (Re3PixelAirVelocity(&p.m_vecPosition,air)) {
        const float side = (TheCamera.m_viewMatrix * (p.m_vecPosition+air)).x -
                           (TheCamera.m_viewMatrix * p.m_vecPosition).x;
        flame.lean += std::clamp(side*.087f,-.48f,.48f);
    }
#endif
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

namespace {
// Follow one stream of burning gas from a persistent opening. Each row
// has its own depth, heat and width. A distant sky or wall must not apply
// its fog to half of a foreground flame during the weather composite.
void DrawBayFire(const Lid& lid,float seconds)
{
    const auto toEye=TheCamera.GetPosition()-lid.exit;
    if(toEye.MagnitudeSqr()>85.f*85.f)return;
    auto side=CrossProduct(CVector(0,0,1),toEye);
    if(side.MagnitudeSqr()<.001f)side=lid.across;
    side.Normalise();
    CVector wind(0,0,0);
#ifdef RW_D3D9
    Re3PixelAirVelocity(&lid.exit,wind);
#endif
    const auto relative=wind-lid.motion;
    const auto bend=relative*(.22f/(1.f+.17f*relative.Magnitude()));
    const float time=seconds*10.f+float(lid.id%127);
    // Build the three tongues in one batch using the original flame raster.
    constexpr int rows=13;
    RwIm3DVertex vertices[3*rows*2];
    RwImVertexIndex indices[3*(rows-1)*6];
    int count=0;
    for(int k=-1;k<=1;++k){
        const float phase=time+2.17f*k;
        const float pulse=.86f+.14f*std::sin(phase)+.12f*std::sin(phase*1.73f);
        const float height=lid.flow.height*pulse*(k?.72f:1.f);
        const float width=lid.flow.width*(k?.57f:.84f);
        CVector pos=lid.exit+lid.across*(k*width*.84f);
        CVector hit,normal;
        float contact=1.f;
        for(int j=0;j<rows;++j){
            const float s=float(j)/(rows-1);
            const float wave=std::sin(phase-5.f*s)+.43f*std::sin(1.81f*phase-8.f*s);
            if(j){
                const auto rise=CVector(0,0,1)+lid.outward*(.85f*(1.f-s))+
                    bend*(1.55f*s)+side*(.53f*wave);
                auto next=pos+rise*(height/(rows-1));
                if(Surface(pos,next,hit,normal)){
                    next+=normal*(.016f-DotProduct(next-hit,normal));
                    contact*=.54f;
                }
                pos=next;
            }
            const float ripple=std::sin(phase*1.52f-s*16.f);
            const float r=width*(1.14f-1.04f*s)*(.94f+.21f*wave+.15f*ripple);
            const float f=contact*(1.f-s*s)*(.9f+.10f*ripple);
            const auto curl=side*(width*s*(wave*.43f+.16f*ripple));
            const int base=2*((k+1)*rows+j);
            for(int edge=0;edge<2;++edge){
                const auto p=pos+curl+side*(edge?r:-r);
                auto* v=&vertices[base+edge];
                RwIm3DVertexSetPos(v,p.x,p.y,p.z);
                RwIm3DVertexSetU(v,float(edge));
                RwIm3DVertexSetV(v,1.f-s);
                RwIm3DVertexSetRGBA(v,uint8(244*f),uint8((191.f-139.f*s)*f),
                                     uint8((85.f-80.f*s)*f),255);
            }
            if(j){
                for(int offset:{-2,-1,0,0,-1,1})indices[count++]=RwImVertexIndex(base+offset);
            }
        }
    }
    if(RwIm3DTransform(vertices,3*rows*2,nullptr,rwIM3D_VERTEXUV)){
        RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST,indices,count);
        RwIm3DEnd();
    }
}
}
static void RenderVapour(uint32 now,bool jetLayer)
{
    const auto& steam=mod_ParticleSystemManager.m_aParticles[PARTICLE_STEAM2];
    if(steam.m_ppRaster && *steam.m_ppRaster &&
       std::any_of(vapour.begin(),vapour.end(),[jetLayer](const Vapour& q){return q.active && q.jet==jetLayer;})){
        WithFlareState(*steam.m_ppRaster,[&]{
            RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)rwBLENDSRCALPHA);
            RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)rwBLENDINVSRCALPHA);
            CSprite::InitSpriteBuffer2D();
            for(const auto& q:vapour){
                if(!q.active || q.jet!=jetLayer)continue;
                const float age=(now-q.born)*.001f;
                const auto medium=pixel_fire::Cool(age,q.jet,q.growth);
                if(medium.density<=0)continue;
                CVector screen;
                float w,h;
                if(!CSprite::CalcScreenCoors(q.detail,&screen,&w,&h,true))continue;
                const float r=medium.radius;
                const float phase=(q.born%4096)*.01534f;
                const float roll=phase+age*(1.9f+.7f*std::cos(phase));
                const float a=(q.jet?165.f:121.f)*medium.density;
                // Animate the original steam texture about the moving cloud
                // centre. Grow the eddy at its rim as it entrains cool air.
                const float edge=std::min(.51f,age*.95f);
                for(int lobe=0;lobe<2;++lobe){
                    const float offset=lobe?edge:-.32f*edge;
                    const float radius=r*(lobe?.77f:1.19f);
                    CSprite::RenderBufferedOneXLUSprite_Rotate_Dimension(
                        screen.x+offset*r*w*std::cos(roll),screen.y+offset*r*h*std::sin(roll),screen.z,
                        radius*w,radius*h*.86f,uint8(medium.red),uint8(medium.green),uint8(medium.blue),
                        255,1.f/screen.z,roll*57.29578f+float(lobe)*90.f,uint8(a*(lobe?.49f:.82f)));
                }
            }
            CSprite::FlushSpriteBuffer();
        });
    }
}

void Re3PixelRenderJet()
{
    if (!Re3PixelUsesSurface())return;
    const auto now=CTimer::GetTimeInMilliseconds();
    RenderVapour(now,false);
    const auto& engine=mod_ParticleSystemManager.m_aParticles[PARTICLE_CARFLAME];
    const auto active=[](const Lid& lid){
        return lid.valid && lid.burning && CTimer::GetFrameCounter()-lid.frame<=1;
    };
    if(engine.m_ppRaster && *engine.m_ppRaster && std::any_of(lids.begin(),lids.end(),active)){
        WithFlareState(*engine.m_ppRaster,[&]{
            for(const auto& lid:lids)if(active(lid))DrawBayFire(lid,(now%64000)*.001f);
        });
    }
    if(Gta2kReferenceFireProfile(PARTICLE_FIREBALL))return;
    if(Re3PixelDeferJet()){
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
    // Composite the cool fuel sheath over the additive edge, otherwise
    // overlapping sprites drive all three channels into saturation.
    RenderVapour(now,true);
}
