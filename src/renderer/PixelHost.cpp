#ifdef RW_D3D9
#define WITHD3D
#include "common.h"
#include "BetaPress.h"
#include "PixelHost.h"
#include "CollectionFeatures.h"
#include "PixelHostScene.h"
#include "SpatialHost.h"
#include "PixelService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "main.h"
#include "Timecycle.h"
#include "Weather.h"
#include "SanAndreasWind.h"
#include "PixelStorm.h"
#ifdef INTEGRATED_BETA
#include "CollectionFeatures.h"
#endif
#include "ZoneCull.h"
#include "Clock.h"
#include "Timer.h"
#include "WaterLevel.h"
#include "WaterCannon.h"
#include "ParametricWaterHost.h"
#include "ParticleObject.h"
#include "ParticleMgr.h"
#include "Particle.h"
#include "PointLights.h"
#include "EffectsHost.h"
#include "Camera.h"
#include "World.h"
#include "Pools.h"
#include "ModelInfo.h"
#include "ModelIndices.h"
#include "Vehicle.h"
#include "Automobile.h"
#include "Heli.h"
#include "FireHost.h"
#include "CarCtrl.h"
#include "TimecycleChoice.h"
#include "VisibilityPlugins.h"
#include "RwHelper.h"
#include "Sprite.h"
#include "Coronas.h"
#include "Draw.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_set>
#include <vector>
#ifdef RW_D3D9
#include "FacadeWindowLayouts.h"
#include "PixelSignShader.h"
#include "PixelSignMaterials.h"
#include "PixelSignVertexShader.h"
#endif
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
extern RwTexture *gpWaterTex, *gpWatersprayTex[3], *gpRainSplashTex[5];
extern RwRGBAReal AmbientLightColourForFrame,AmbientLightColourForFrame_PedsCarsAndObjects;
using gta2k::pixel::NightFixtureIntensity;
using gta2k::pixel::StadiumModel;
using gta2k::pixel::SubmitStadiumFloodlights;
static float SignEmission(const char* texture, int model)
{
    // subposter05 contains the printed 69th Street face under the three lamps.
    // Other uses of this texture keep their normal emission.
    if (model == 3042 && texture && !_stricmp(texture, "poster2_128lit") &&
        CollectionFeatures::BetaStory()) return 0.f;
    return gta2k_pixel::SignEmission(texture, model);
}

namespace rw {namespace d3d {
extern void* (*re3PixelDepthProvider)(Camera*,void*);
extern void (*re3PixelReleaseProvider)();
void setDepthSurface(void*);
void setPixelWeatherFog(bool);
void re3PixelMaterialReplay(void (*)(void*),void*);
extern float gta2kWorldPrelight;
extern bool gta2kWorldEmission;
}}
namespace {
std::array<rw::Camera*,6> cameras{};
std::array<CVector,6> eyes{};
IDirect3DPixelShader9* signShader=nullptr;
IDirect3DTexture9* facadeAtlas=nullptr;
IDirect3DBaseTexture9* previousFacadeTexture=nullptr;
constexpr unsigned FacadeAtlasSlot=2;
constexpr D3DSAMPLERSTATETYPE facadeSamplerStates[]={
    D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER,D3DSAMP_SRGBTEXTURE
};
DWORD previousFacadeSampler[std::size(facadeSamplerStates)]{};

bool MakeFacadeAtlas(IDirect3DDevice9* device){
    using namespace gta2k_pixel;
    if(facadeAtlas)return true;
    if(FAILED(device->CreateTexture(PaneAtlasSize,PaneAtlasSize,1,0,D3DFMT_A8R8G8B8,
                                    D3DPOOL_MANAGED,&facadeAtlas,nullptr)))return false;
    D3DLOCKED_RECT pixels{};
    if(FAILED(facadeAtlas->LockRect(0,&pixels,nullptr,0))){
        facadeAtlas->Release();
        facadeAtlas=nullptr;
        return false;
    }
    auto row=[&](unsigned y){return reinterpret_cast<DWORD*>(static_cast<char*>(pixels.pBits)+pixels.Pitch*y);};
    for(unsigned y=0;y<PaneAtlasSize;++y)std::fill_n(row(y),PaneAtlasSize,0u);
    WriteFacadePaneRows([&](unsigned x,unsigned y,unsigned width,unsigned,unsigned pane,unsigned flags){
        std::fill_n(row(y)+x,width,(flags<<24) | (pane<<16));
    });
    facadeAtlas->UnlockRect(0);
    return true;
}

bool BindFacadeAtlas(){
    auto* device=rw::d3d::d3ddevice;
    if(!device || !MakeFacadeAtlas(device))return false;
    rw::d3d::flushCache();
    if(FAILED(device->GetTexture(FacadeAtlasSlot,&previousFacadeTexture)))return false;
    if(FAILED(device->SetTexture(FacadeAtlasSlot,facadeAtlas))){
        if(previousFacadeTexture)previousFacadeTexture->Release();
        previousFacadeTexture=nullptr;
        return false;
    }
    const DWORD settings[]={D3DTEXF_POINT,D3DTEXF_POINT,D3DTEXF_NONE,FALSE};
    for(unsigned i=0;i<std::size(facadeSamplerStates);++i){
        device->GetSamplerState(FacadeAtlasSlot,facadeSamplerStates[i],&previousFacadeSampler[i]);
        device->SetSamplerState(FacadeAtlasSlot,facadeSamplerStates[i],settings[i]);
    }
    return true;
}
IDirect3DVertexShader9* signVertexShader=nullptr;
int selectedWorldModel=-1;
constexpr rw::RenderState stateNames[]={rw::ZTESTENABLE,rw::ZWRITEENABLE,rw::VERTEXALPHA,rw::FOGENABLE,rw::CULLMODE,rw::SRCBLEND,rw::DESTBLEND};
std::array<uint32,7> captureStates{};
bool capturing=false;
bool collectingMaterials=false;
std::vector<CEntity*> submittedMaterials;
std::unordered_set<CEntity*> submittedMaterialSet;
const Re3PixelService* fixtureLightSubmission=nullptr;
bool pixelSuspended=false;
const Re3PixelService* Service(){
    if(pixelSuspended)return nullptr;
    const auto* host=Re3GetModApi(RE3_MOD_API_VERSION);
    if(!host || host->size<sizeof(Re3ModApi) || !host->service)return nullptr;
    const auto* api=static_cast<const Re3PixelService*>(host->service("gta2k-pixelgfx",1));
    return api && api->size>=offsetof(Re3PixelService,surface) && api->version==1?api:nullptr;
}
void Flush(void*){rw::d3d::flushCache();}
void SetDepth(void*,void* surface){rw::d3d::setDepthSurface(surface);}
void Log(void*,const char* text){OutputDebugStringA(text);}
void ReleaseCameras(void*){
    for(auto*& camera:cameras){
        if(!camera)continue;
        if(camera->world)camera->world->removeCamera(camera);
        if(camera->frameBuffer){camera->frameBuffer->destroy();camera->frameBuffer=nullptr;}
        if(camera->zBuffer){camera->zBuffer->destroy();camera->zBuffer=nullptr;}
        auto* frame=camera->getFrame();camera->setFrame(nullptr);
        if(frame)frame->destroy();camera->destroy();camera=nullptr;
    }
}
uint32_t PrepareCamera(void*,const Re3PixelShadowRequest* request,float* outputSpan){
    if(!request || !outputSpan || request->index>=cameras.size() || request->size<256 || request->size>4096 ||
       !std::isfinite(request->radius) || request->radius<=0 || !Scene.world)return 0;
    auto*& camera=cameras[request->index];
    if(camera && unsigned(camera->frameBuffer->width)!=request->size)ReleaseCameras(nullptr);
    if(!camera){
        camera=rw::Camera::create();if(!camera)return 0;
        auto* frame=rw::Frame::create();if(!frame){ReleaseCameras(nullptr);return 0;}camera->setFrame(frame);
        camera->frameBuffer=rw::Raster::create(request->size,request->size,32,rw::Raster::CAMERATEXTURE|rw::Raster::C8888);
        camera->zBuffer=rw::Raster::create(16,16,0,rw::Raster::ZBUFFER);
        if(!camera->frameBuffer || !camera->zBuffer){ReleaseCameras(nullptr);return 0;}
        camera->setProjection(rw::Camera::PARALLEL);Scene.world->addCamera(camera);
    }
    camera->setProjection(rw::Camera::PARALLEL);
    const CVector eye(request->eye[0],request->eye[1],request->eye[2]);
    const CVector axis(request->sun[0],request->sun[1],request->sun[2]);
    const auto forward=axis*-1.f;
    const auto reference=std::abs(forward.z)>.99f?CVector(0,1,0):CVector(0,0,1);
    auto right=CrossProduct(reference,forward);right.Normalise();const auto up=CrossProduct(forward,right);
    const float span=request->radius*4+300,texel=request->radius*2/request->size;
    const float x=std::floor(DotProduct(eye,right)/texel)*texel,y=std::floor(DotProduct(eye,up)/texel)*texel;
    const auto centre=eye+right*(x-DotProduct(eye,right))+up*(y-DotProduct(eye,up));
    auto& matrix=camera->getFrame()->matrix;
    matrix.right=right;matrix.up=up;matrix.at=forward;matrix.pos=centre+axis*(span*.5f);
    matrix.flags=0;matrix.optimize();
    camera->getFrame()->transform(&matrix,rw::COMBINEREPLACE);
    const rw::V2d window{request->radius,request->radius};camera->setViewWindow(&window);
    camera->setNearPlane(1);camera->setFarPlane(span);camera->fogPlane=span*.8f;
    eyes[request->index]=eye;*outputSpan=span-1;return 1;
}
unsigned DrawAtomic(rw::Atomic* atomic){
    if(!atomic || !(atomic->getFlags()&rw::Atomic::RENDER) || !atomic->geometry || !atomic->getFrame())return 0;
    auto* pipeline=atomic->getPipeline();if(!pipeline)return 0;pipeline->render(atomic);return 1;
}
bool shadowPass=false;
struct ShadowCandidate {
    CEntity* entity;
    CBaseModelInfo* model;
    rw::Sphere bounds;
};
// The shadow cameras render synchronously. Keep all eligible objects, including
// those outside the first camera, only until this capture group ends.
std::vector<ShadowCandidate> shadowCandidates;

bool GetCandidate(CEntity* entity,ShadowCandidate& candidate){
    if(!entity || !entity->m_rwObject || !entity->bIsVisible)return false;
    // These are the bounds used by CEntity::GetBoundCentre/GetBoundRadius.
    const int id=entity->GetModelIndex();
    if(id<0 || id>=MODELINFOSIZE)return false;
    auto* model=CModelInfo::GetModelInfo(id);
    auto* collision=model?model->GetColModel():nullptr;
    if(!collision)return false;
    const auto centre=entity->GetMatrix()*collision->boundingSphere.center;
    const float radius=collision->boundingSphere.radius;
    if(!std::isfinite(radius) || radius<=0 || !std::isfinite(centre.x) || !std::isfinite(centre.y) || !std::isfinite(centre.z))return false;
    candidate={entity,model,{{centre.x,centre.y,centre.z},radius}};
    return true;
}
unsigned DrawCandidate(const ShadowCandidate& candidate,rw::Camera* camera){
    auto* entity=candidate.entity;
    auto* model=candidate.model;
    const auto& bound=candidate.bounds;
    if(camera->frustumTestSphere(&bound)==rw::Camera::SPHEREOUTSIDE)return 0;
    // The campaign's timed window cards are additive decoration, not walls.
    // Replaying their full quads into a shadow depth buffer blocks the actual
    // facade behind them, even where the window texture is transparent.
    if(shadowPass && Re3PixelIsWindowOverlay(entity))return 0;
    if(shadowPass && entity->bIsBIGBuilding &&
       (model->GetModelType()==MITYPE_SIMPLE || model->GetModelType()==MITYPE_TIME)){
        auto* simple=static_cast<CSimpleModelInfo*>(model);
        auto* detail=simple->GetRelatedModel();
        // The resident low-detail shell must not shadow its own loaded detail.
        if(detail && detail->GetRwObject() && detail->m_alpha==255)return 0;
    }
    if(!std::strcmp(model->GetModelName(),"com_spotbeams") ||
        !std::strcmp(model->GetModelName(),"com_spotlites"))return 0;
    if(RwObjectGetType(entity->m_rwObject)==rpATOMIC)return DrawAtomic(reinterpret_cast<rw::Atomic*>(entity->m_rwObject));
    if(RwObjectGetType(entity->m_rwObject)!=rpCLUMP)return 0;
    unsigned count=0;
    RpClumpForAllAtomics(reinterpret_cast<rw::Clump*>(entity->m_rwObject),[](RpAtomic* atomic,void* data){
        *static_cast<unsigned*>(data)+=DrawAtomic(atomic);return atomic;
    },&count);return count;
}
unsigned Draw(CEntity* entity,rw::Camera* camera){
    ShadowCandidate candidate;
    return GetCandidate(entity,candidate)?DrawCandidate(candidate,camera):0;
}
template<class Pool,class Visitor> void VisitPixelPool(Pool* pool,Visitor visit){
    if(!pool)return;
    if(Re3View.classic){
        pool->ForEachOccupied(visit);
        return;
    }
    for(int i=0;i<pool->GetSize();++i)
        if(auto* entity=pool->GetSlot(i))visit(entity);
}
template<class Pool> unsigned DrawPool(Pool* pool,rw::Camera* camera){
    unsigned count=0;
    VisitPixelPool(pool,[&](CEntity* entity){
        ShadowCandidate candidate;
        if(!GetCandidate(entity,candidate))return;
        if(Re3View.classic)shadowCandidates.push_back(candidate);
        count+=DrawCandidate(candidate,camera);
    });
    return count;
}
uint32_t CaptureCamera(void*,uint32_t index,float matrix[16],uint32_t* casters){
    if(index>=cameras.size() || !cameras[index] || !matrix || !casters || !Scene.camera)return 0;
    const bool firstCamera=!capturing;
    if(firstCamera){
        shadowCandidates.clear();
        for(unsigned i=0;i<7;++i)captureStates[i]=rw::GetRenderState(stateNames[i]);
        rw::d3d::flushCache();RwCameraEndUpdate(Scene.camera);capturing=true;
    }
    auto* camera=cameras[index];
    rw::RGBA clear{255,255,255,255};camera->clear(&clear,rw::Camera::CLEARIMAGE|rw::Camera::CLEARZ);
    // Pinned librw Camera::beginUpdate returns void.
    camera->beginUpdate();
    {
        rw::SetRenderState(rw::ZTESTENABLE,TRUE);rw::SetRenderState(rw::ZWRITEENABLE,TRUE);
        rw::SetRenderState(rw::VERTEXALPHA,FALSE);rw::SetRenderState(rw::FOGENABLE,FALSE);rw::SetRenderState(rw::CULLMODE,rw::CULLNONE);
        shadowPass=true;
        if(Re3View.classic && !firstCamera){
            *casters=0;
            for(const auto& candidate:shadowCandidates)
                *casters+=DrawCandidate(candidate,camera);
        }else{
            *casters=DrawPool(CPools::GetBuildingPool(),camera)+DrawPool(CPools::GetTreadablePool(),camera)+
                DrawPool(CPools::GetObjectPool(),camera)+DrawPool(CPools::GetVehiclePool(),camera)+DrawPool(CPools::GetPedPool(),camera);
        }
        shadowPass=false;
        rw::d3d::flushCache();float view[16];std::memcpy(view,&camera->devView,sizeof(view));const auto& eye=eyes[index];
        for(unsigned j=0;j<3;++j)view[12+j]+=eye.x*view[j]+eye.y*view[4+j]+eye.z*view[8+j];
        const auto* projection=reinterpret_cast<const float*>(&camera->devProj);
        for(unsigned r=0;r<4;++r)for(unsigned c=0;c<4;++c){matrix[r*4+c]=0;for(unsigned k=0;k<4;++k)matrix[r*4+c]+=view[r*4+k]*projection[k*4+c];}
        camera->endUpdate();
    }
    return 1u;
}
void EndCapture(void*){
    shadowCandidates.clear();
    if(!capturing)return;
    RwCameraBeginUpdate(Scene.camera);
    for(unsigned i=0;i<7;++i)rw::SetRenderState(stateNames[i],captureStates[i]);
    capturing=false;
}
void Triangles(void*,const Re3PixelVertex* input,uint32_t count){
    if(!input || !count || count>2048 || count%3 || !Scene.camera)return;
    std::vector<RwIm3DVertex> vertices(count);
    std::vector<RwImVertexIndex> indices(count);
    for(unsigned i=0;i<count;++i){
        const auto& v=input[i];if(!std::isfinite(v.position[0]+v.position[1]+v.position[2]))return;
        RwIm3DVertexSetPos(&vertices[i],v.position[0],v.position[1],v.position[2]);
        RwIm3DVertexSetRGBA(&vertices[i],v.colour[0],v.colour[1],v.colour[2],v.colour[3]);
        indices[i]=RwImVertexIndex(i);
    }
    std::array<uint32,7> saved{};for(unsigned i=0;i<7;++i)saved[i]=rw::GetRenderState(stateNames[i]);
    auto* texture=rw::GetRenderStatePtr(rw::TEXTURERASTER);
    rw::d3d::flushCache();rw::SetRenderStatePtr(rw::TEXTURERASTER,nullptr);
    rw::SetRenderState(rw::ZTESTENABLE,TRUE);rw::SetRenderState(rw::ZWRITEENABLE,TRUE);
    rw::SetRenderState(rw::VERTEXALPHA,FALSE);rw::SetRenderState(rw::FOGENABLE,FALSE);rw::SetRenderState(rw::CULLMODE,rw::CULLNONE);
    if(RwIm3DTransform(vertices.data(),count,nullptr,0)){RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST,indices.data(),count);RwIm3DEnd();}
    rw::d3d::flushCache();rw::SetRenderStatePtr(rw::TEXTURERASTER,texture);
    for(unsigned i=0;i<7;++i)rw::SetRenderState(stateNames[i],saved[i]);
}
uint32_t ModelSources(void*,const char* name,float* positions,float* directions,uint32_t count){
    if(!name || !positions || !directions || count>8)return 0;
    int id=-1;if(!CModelInfo::GetModelInfo(name,&id))return 0;
    auto* pool=CPools::GetBuildingPool();if(!pool)return 0;
    for(int i=0;i<pool->GetSize();++i){
        auto* e=pool->GetSlot(i);if(!e || e->GetModelIndex()!=id || !e->bIsVisible)continue;
        for(unsigned j=0;j<count;++j){
            const auto p=e->GetMatrix()*CVector(positions[j*3],positions[j*3+1],positions[j*3+2]);
            const auto d=Multiply3x3(e->GetMatrix(),CVector(directions[j*3],directions[j*3+1],directions[j*3+2]));
            positions[j*3]=p.x;positions[j*3+1]=p.y;positions[j*3+2]=p.z;
            directions[j*3]=d.x;directions[j*3+1]=d.y;directions[j*3+2]=d.z;
        }return 1;
    }return 0;
}
uint32_t PrepareSpot(void*,uint32_t index,uint32_t size,const float* source,const float* direction,float range,float slope){
    if(!source || !direction || range<1 || range>1000 || slope<=0 || slope>1)return 0;
    Re3PixelShadowRequest request{index,size,{source[0],source[1],source[2]},{-direction[0],-direction[1],-direction[2]},range};
    float span=0;if(!PrepareCamera(nullptr,&request,&span))return 0;
    auto* camera=cameras[index];camera->setProjection(rw::Camera::PERSPECTIVE);
    auto matrix=camera->getFrame()->matrix;matrix.pos={source[0],source[1],source[2]};
    matrix.flags=0;matrix.optimize();
    camera->getFrame()->transform(&matrix,rw::COMBINEREPLACE);
    const rw::V2d window{slope,slope};camera->setViewWindow(&window);
    camera->setNearPlane(.2f);camera->setFarPlane(range);camera->fogPlane=range*.8f;
    const auto& eye=Scene.camera->getFrame()->getLTM()->pos;eyes[index]=eye;
    return 1;
}
uint32_t CaptureEmission(void*,void*);
uint32_t CaptureMaterials(void*,const Re3PixelMaterialCapture*);
uint32_t NearbyActors(Re3PixelActor* out,uint32_t capacity){
    if(!out || !capacity || !Scene.camera || !Scene.camera->getFrame())return 0;
    const CVector eye=Scene.camera->getFrame()->getLTM()->pos;
    // Keep only nearby entries. No allocation, sorting of the entire pool or
    // references to engine objects outside this synchronous query.
    struct Candidate { CPhysical* entity; uint32_t id,kind; float distance2; };
    Candidate nearest[64];
    capacity=(std::min)(capacity,uint32_t(64));
    uint32_t count=0;
    auto consider=[&](CPhysical* entity,uint32_t ref,uint32_t kind){
        const float d=(entity->GetPosition()-eye).MagnitudeSqr();
        const float range=kind==RE3_WAKE_AIRCRAFT?420.f:80.f;
        if(!(d<=range*range) || (count==capacity && d>=nearest[count-1].distance2))return;
        if(count<capacity)++count;
        uint32_t i=count-1;
        while(i && d<nearest[i-1].distance2){nearest[i]=nearest[i-1];--i;}
        nearest[i]={entity,(ref<<2)|kind,kind,d};
    };
    if(auto* pool=CPools::GetVehiclePool()){
        for(int i=0;i<pool->GetSize();++i){
            auto* car=pool->GetSlot(i);
            if(car)
                consider(car,pool->GetIndex(car),(car->GetModelIndex()==MI_AIRTRAIN ||
                    car->GetModelIndex()==MI_DEADDODO || car->GetModelIndex()==MI_DODO)?
                    RE3_WAKE_AIRCRAFT:RE3_WAKE_VEHICLE);
        }
    }
    if(auto* pool=CPools::GetPedPool()){
        for(int i=0;i<pool->GetSize();++i){
            auto* ped=pool->GetSlot(i);
            if(ped && !ped->InVehicle())
                consider(ped,pool->GetIndex(ped),RE3_WAKE_FOOT);
        }
    }
    if(auto* pool=CPools::GetObjectPool()){
        for(int i=0;i<pool->GetSize();++i){
            auto* obj=pool->GetSlot(i);
            if(obj && obj->GetMoveSpeed().MagnitudeSqr()>.00001f)
                consider(obj,uint32_t(pool->GetIndex(obj))|0x20000000u,RE3_WAKE_VEHICLE);
        }
    }
    for(uint32_t i=0;i<count;++i){
        const auto& entry=nearest[i];
        auto* entity=entry.entity;
        const auto& p=entity->GetPosition();
        const auto& right=entity->GetRight();
        const auto& forward=entity->GetForward();
        const auto v=entity->GetMoveSpeed()*GAME_SPEED_TO_METERS_PER_SECOND;
        CVector size=entry.kind==RE3_WAKE_FOOT?CVector(.6f,.5f,1.8f):CVector(1.9f,4.2f,1.5f);
        if(entity->GetModelIndex()>=0){
            if(auto* model=entity->GetColModel()){
                const auto bounds=model->boundingBox.max-model->boundingBox.min;
                if(bounds.x>0 && bounds.y>0 && bounds.z>0)size=bounds;
            }
        }
        out[i]={entry.id,entry.kind,{p.x,p.y,p.z},{v.x,v.y,v.z},
                {right.x,right.y,right.z},{forward.x,forward.y,forward.z},size.x,size.y,size.z};
        if(entry.kind==RE3_WAKE_AIRCRAFT){
            auto& a=out[i];
            const int id=entity->GetModelIndex();
            const auto tip=Re3PixelAircraftTip(static_cast<CVehicle*>(entity));
            const CVector centre=entity->GetMatrix()*CVector(0,tip.y,tip.z);
            a.position[0]=centre.x;a.position[1]=centre.y;a.position[2]=centre.z;
            if(std::abs(tip.x)>.1f)a.width=2.f*std::abs(tip.x);
            // Plane.cpp divides path velocity by 60. The flyable car uses game units.
            if(id!=MI_DODO)
                for(auto& speed:a.velocity)speed*=60.f/GAME_SPEED_TO_METERS_PER_SECOND;
        }
        if(entry.kind!=RE3_WAKE_FOOT && entity->GetModelIndex()>=0){
            const auto* model=entity->GetColModel();
            if(!model || !model->spheres)continue;
            for(int j=0;j<model->numSpheres && out[i].sphere_count<32;++j){
                const auto& sphere=model->spheres[j];
                if(!(sphere.radius>.05f && sphere.radius<8.f))continue;
                auto& s=out[i].spheres[out[i].sphere_count++];
                s[0]=sphere.center.x;s[1]=sphere.center.y;s[2]=sphere.center.z;s[3]=sphere.radius;
            }
        }
    }
    return count;
}
uint32_t RotatingParts(Re3PixelRotor* out,uint32_t capacity){
    auto* pool=CPools::GetVehiclePool();
    if(!pool || !out || !capacity || !Scene.camera || !Scene.camera->getFrame())return 0;
    const CVector eye=Scene.camera->getFrame()->getLTM()->pos;
    uint32_t n=0;
    for(int i=0;i<pool->GetSize();++i){
        auto* v=pool->GetSlot(i);
        if(!v || !v->m_rwObject || v->GetStatus()==STATUS_WRECKED)continue;
        const float d2=(v->GetPosition()-eye).MagnitudeSqr();
        if(d2>65*65)continue;
        const uint32_t id=uint32_t(pool->GetIndex(v))<<3;
        const auto append=[&](unsigned part,unsigned kind,CVector centre,CVector axis,CVector forward,
                              float radius,float phase,float slip){
            if(n>=capacity || !(radius>.05f && radius<15.f) || !std::isfinite(phase))return;
            out[n++]={id+part,kind,{centre.x,centre.y,centre.z},{axis.x,axis.y,axis.z},
                {forward.x,forward.y,forward.z},radius,phase,slip};
        };
        const auto rotor=[&](unsigned part,RwFrame* node,CVector axis,float angle,float radius){
            if(!node || !GetFirstObject(node))return;
            const auto* a=reinterpret_cast<RpAtomic*>(GetFirstObject(node));
            if(!(RpAtomicGetFlags(a)&rpATOMICRENDER))return;
            const auto p=RwFrameGetMatrix(node)->pos;
            append(part,RE3_AIR_ROTOR,v->GetMatrix()*CVector(p.x,p.y,p.z),axis,v->GetForward(),radius,angle,0.f);
        };
        if(v->IsHeli()){
            auto* h=static_cast<CHeli*>(v);
            rotor(4,h->m_aHeliNodes[HELI_TOPROTOR],-v->GetUp(),h->m_fRotorRotation,5.6f);
            rotor(5,h->m_aHeliNodes[HELI_BACKROTOR],v->GetRight(),h->m_fRotorRotation,1.05f);
        }else if(v->IsCar()){
            auto* car=static_cast<CAutomobile*>(v);
            if(v->GetModelIndex()==MI_DODO)
                rotor(6,car->m_aCarNodes[CAR_WINDSCREEN],-v->GetForward(),car->m_fPropellerRotation,1.1f);
            if(d2>26*26)continue;
            const auto* model=static_cast<CVehicleModelInfo*>(CModelInfo::GetModelInfo(v->GetModelIndex()));
            if(!model)continue;
            const float radius=.5f*model->m_wheelScale;
            for(unsigned k=0;k<4;++k){
                if(car->m_aWheelTimer[k]<=0 || car->Damage.GetWheelStatus(k)==WHEEL_STATUS_MISSING)continue;
                const bool slip=car->m_aWheelState[k]==WHEEL_STATE_SPINNING;
                if(!slip && v->GetMoveSpeed().MagnitudeSqr()<.0001f)continue;
                const float steer=(k==CARWHEEL_FRONT_LEFT || k==CARWHEEL_FRONT_RIGHT)?car->m_fSteerAngle:0.f;
                const auto forward=v->GetForward()*std::cos(steer)-v->GetRight()*std::sin(steer);
                const auto centre=car->m_aWheelColPoints[k].point+v->GetUp()*radius;
                const float side=k==CARWHEEL_FRONT_LEFT || k==CARWHEEL_REAR_LEFT?-1.f:1.f;
                append(k,RE3_AIR_WHEEL,centre,v->GetUp(),forward,radius,car->m_aWheelRotation[k],slip?side:0.f);
            }
        }
    }
    return n;
}
uint32_t ParticleSnapshot(uint32_t type,Re3PixelDrop* out,uint32_t capacity){
    if(!out || type>=MAX_PARTICLES)return 0;
    uint32_t n=0;
    for(auto* q=mod_ParticleSystemManager.m_aParticles[type].m_pParticles;q && n<capacity;q=q->m_pNext){
        const auto& p=q->m_vecPosition;
        const auto& v=q->m_vecVelocity;
        out[n++]={{p.x,p.y,p.z},{v.x,v.y,v.z},q->m_fSize,q->m_nAlpha/255.f,
                  static_cast<uint32_t>(reinterpret_cast<uintptr_t>(q)/sizeof(CParticle))};
    }
    return n;
}
void* WaterTexture(uint32_t kind){
    // Use the owning texture slots, which are cleared on particle/TXD shutdown.
    // Resolve every draw so resets and live replacements never leave cached rasters.
    RwTexture* tex=nullptr;
    switch(kind){
    case RE3_PIXEL_WATER_DETAIL: tex=gpWaterTex;break;
    case RE3_PIXEL_WATER_SPRAY: tex=gpWatersprayTex[2];break;
    case RE3_PIXEL_WATER_SPLASH: tex=gpRainSplashTex[1];break;
    default:return nullptr;
    }
    auto* raster=tex?tex->raster:nullptr;
    // librw preserves D3D8 tags on PC TXDs using the same D3D9 raster extension.
    return raster && (raster->platform==rw::PLATFORM_D3D8 || raster->platform==rw::PLATFORM_D3D9)?GETD3DRASTEREXT(raster)->texture:nullptr;
}
uint32_t WaterSources(Re3PixelSpray* out,uint32_t capacity){
    if(!out || !capacity)return 0;
    uint32_t n=0;
    for(const auto& gun:CWaterCannons::aCannons){
        if(!gun.m_nId)continue;
        int i=gun.m_nCur;
        // The native update may already have advanced the ring this frame.
        if(!gun.m_abUsed[i])i=(i+CWaterCannon::NUM_SEGMENTPOINTS-1)%CWaterCannon::NUM_SEGMENTPOINTS;
        if(!gun.m_abUsed[i])continue;
        const auto& v=gun.m_avecVelocity[i];
        const auto p=gun.m_avecPos[i]-v*CTimer::GetTimeStep();
        out[n++]={RE3_PIXEL_CANNON,{p.x,p.y,p.z},{v.x,v.y,v.z}};
        if(n==capacity)return n;
    }
    for(auto* head:{CParticleObject::pCloseListHead,CParticleObject::pFarListHead}){
        for(auto* obj=head;obj;obj=obj->m_pNext){
            if(obj->m_Type!=POBJECT_FIRE_HYDRANT)continue;
            if(obj->m_nRemoveTimer && CTimer::GetTimeInMilliseconds()>obj->m_nRemoveTimer)continue;
            const auto& p=obj->GetPosition();
            out[n++]={RE3_PIXEL_HYDRANT,{p.x,p.y,p.z},{}};
            if(n==capacity)return n;
        }
    }
    return n;
}
const Re3PixelHost host{sizeof(Re3PixelHost),1,nullptr,Flush,SetDepth,ReleaseCameras,PrepareCamera,CaptureCamera,EndCapture,Log,Triangles,ModelSources,PrepareSpot,CaptureEmission,CaptureMaterials,NearbyActors,RotatingParts,Re3PixelTrace,Re3PixelGround,WaterSources,ParticleSnapshot,WaterTexture,Re3PixelEvaporate,Re3WaterVehicleReflection};
Re3PixelFrame Frame(){
    Re3PixelFrame out{};out.size=sizeof(out);out.version=1;out.native_d3d9=1;out.device=rw::d3d::d3ddevice;out.camera=1;
    if(!Scene.camera || !Scene.camera->getFrame())return out;
    out.valid=1;out.root_raster=Scene.camera->frameBuffer && (!Scene.camera->frameBuffer->parent || Scene.camera->frameBuffer->parent==Scene.camera->frameBuffer);
    out.perspective=Scene.camera->projection==rw::Camera::PERSPECTIVE;
    std::memcpy(out.view,&Scene.camera->devView,sizeof(out.view));std::memcpy(out.projection,&Scene.camera->devProj,sizeof(out.projection));
    const auto& eye=Scene.camera->getFrame()->getLTM()->pos;out.eye[0]=eye.x;out.eye[1]=eye.y;out.eye[2]=eye.z;
    const auto sun=CTimeCycle::GetSunDirection();out.sun[0]=sun.x;out.sun[1]=sun.y;out.sun[2]=sun.z;
    out.far_clip=RwCameraGetFarClipPlane(Scene.camera);
    out.wind=CWeather::Wind;out.rain=CWeather::Rain;out.fog=CWeather::Foggyness;out.cloud=CWeather::CloudCoverage;
    out.weather_mix=CWeather::InterpolationValue;out.old_weather=CWeather::OldWeatherType;out.new_weather=CWeather::NewWeatherType;
    out.hour=CClock::GetHours();out.minute=CClock::GetMinutes();out.second=CClock::GetSeconds();
    out.simulation_ms=CTimer::GetTimeInMilliseconds();
#ifdef INTEGRATED_BETA
    static const bool useWind = CollectionFeatures::Component("sa-wind", false);
    if (useWind) {
        const auto v = sa_wind::Sample(out.wind, uint32_t(out.simulation_ms));
        out.wind_enabled = 1;
        out.wind_velocity[0]=v.x;out.wind_velocity[1]=v.y;out.wind_velocity[2]=v.z;
    }
#endif
    out.directional[0]=CTimeCycle::GetDirectionalRed();out.directional[1]=CTimeCycle::GetDirectionalGreen();out.directional[2]=CTimeCycle::GetDirectionalBlue();
    out.water_found=CWaterLevel::WaterLevelAccordingToRectangles(eye.x,eye.y,&out.water)?1u:0u;
#define RE3_PIXEL_COLOUR(field,prefix) out.field[0]=float(CTimeCycle::Get##prefix##Red());out.field[1]=float(CTimeCycle::Get##prefix##Green());out.field[2]=float(CTimeCycle::Get##prefix##Blue());
    RE3_PIXEL_COLOUR(sky_top,SkyTop) RE3_PIXEL_COLOUR(sky_bottom,SkyBottom)
    RE3_PIXEL_COLOUR(sun_core,SunCore) RE3_PIXEL_COLOUR(sun_corona,SunCorona)
    RE3_PIXEL_COLOUR(cloud_top,FluffyCloudsTop) RE3_PIXEL_COLOUR(cloud_bottom,FluffyCloudsBottom) RE3_PIXEL_COLOUR(fog_colour,Fog)
#undef RE3_PIXEL_COLOUR
    const auto& storm=pixel_storm::storm;
    out.flash=storm.light();
    out.strike_seed=storm.seed;
    out.strike[0]=storm.x;out.strike[1]=storm.y;out.strike[2]=storm.z;
    return out;
}
void SampleFogMotion(Re3PixelFrame& frame){
    if(!FindPlayerPed())return;
    const auto p=FindPlayerCoors();
    frame.wake_source=FindPlayerVehicle()?RE3_WAKE_VEHICLE:RE3_WAKE_FOOT;
    frame.wake_position[0]=p.x;frame.wake_position[1]=p.y;frame.wake_position[2]=p.z;
}
// Native FogReduction also suppresses outdoor cutscenes and downward views.
// Measure shelter at the actual render camera, independent of the player and
// the once-per-several-frames game camera flags. Use simulation time so a
// paused frame or a different render rate does not change exposure.
struct CameraExposure {
    bool valid=false;
    uint64_t time=0;
    float visibility=1;
    CVector eye{};
    void sample(Re3PixelFrame& frame){
        const CVector next(frame.eye[0],frame.eye[1],frame.eye[2]);
        const bool inside=(CCullZones::FindAttributesForCoors(next,nullptr)&ATTRZONE_NORAIN)!=0;
        const float target=inside?0.f:1.f;
        const auto now=frame.simulation_ms;
        if(!valid || now<time || now-time>500 || (next-eye).MagnitudeSqr()>35.f*35.f)
            visibility=target;
        else{
            const float step=float(now-time)/500.f;
            visibility+=std::clamp(target-visibility,-step,step);
        }
        frame.outdoor_visibility=visibility;
        if(inside)frame.weather_flags|=RE3_PIXEL_SHELTER;
        valid=true;time=now;eye=next;
    }
} cameraExposure;
const Re3PixelService* Bind(bool begin=false){
    const auto* api=Service();
    if(api){
        auto frame=Frame();
        if(begin && frame.valid){
            SampleFogMotion(frame);
            frame.weather_flags=RE3_PIXEL_FOG|RE3_PIXEL_RAIN;
            cameraExposure.sample(frame);
#ifdef EX_FIRST_PERSON
            if(TheCamera.Cams[TheCamera.ActiveCam].Mode==CCam::MODE_REAL_1ST_PERSON &&
               FindPlayerVehicle() && FindPlayerVehicle()->CarHasRoof())frame.weather_flags|=RE3_PIXEL_SHELTER;
#endif
        }
        api->bind(api->user,&host,&frame);
    }
    return api;
}
#include "BetaAO.h"
void* Depth(rw::Camera* camera,void* native){
    const auto* api=Bind();if(!api)return BetaAO::Depth(camera,native);uint64_t id=camera==Scene.camera?1u:0u;
    for(unsigned i=0;i<cameras.size();++i)if(camera==cameras[i])id=i+2;
    void* selected=api->depth(api->user,id,native);
    return id==1 ? BetaAO::Depth(camera,native,selected) : selected;
}
void Release(){BetaAO::Release();if(const auto* api=Service())api->release(api->user);cameraExposure.valid=false;ReleaseCameras(nullptr);if(signShader){signShader->Release();signShader=nullptr;}if(signVertexShader){signVertexShader->Release();signVertexShader=nullptr;}if(facadeAtlas){facadeAtlas->Release();facadeAtlas=nullptr;}}
}
Re3PixelFacadeAtlasScope::Re3PixelFacadeAtlasScope(bool enable):active(enable && BindFacadeAtlas()){}
Re3PixelFacadeAtlasScope::~Re3PixelFacadeAtlasScope(){
    if(!active)return;
    auto* device=rw::d3d::d3ddevice;
    device->SetTexture(FacadeAtlasSlot,previousFacadeTexture);
    if(previousFacadeTexture)previousFacadeTexture->Release();
    previousFacadeTexture=nullptr;
    for(unsigned i=0;i<std::size(facadeSamplerStates);++i)
        device->SetSamplerState(FacadeAtlasSlot,facadeSamplerStates[i],previousFacadeSampler[i]);
}
void Re3PixelFacadeMaterial(const rw::Texture* texture,CEntity* entity,float night){
    using namespace gta2k_pixel;
    float layout[4]{};
    if(night>0.f && entity && entity->IsBuilding() && texture && texture->raster){
        SelectFacadeWindow(texture->name,texture->raster->width,texture->raster->height,
                           night,gta2k::pixel::FacadeSeed(entity->GetPosition()),layout);
    }
    rw::d3d::d3ddevice->SetPixelShaderConstantF(30,layout,1);
}
void Re3PixelWaterColour(unsigned char& r,unsigned char& g,unsigned char& b){
    if(Gta2kTimecycle!=0 || CWeather::LightningFlash)return;
    const auto* api=Service();if(!api)return;
    const float gain=api->setting(api->user,17),factor=.12f+.88f*std::clamp(gain,0.f,1.f);
    r=uint8(r*factor);g=uint8(g*factor);b=uint8(b*factor);
}
void Re3PixelLitterColour(const CVector& position,unsigned char& r,unsigned char& g,unsigned char& b){
    if(Gta2kTimecycle!=0 || CWeather::LightningFlash)return;
    const auto* api=Service();if(!api || api->size<offsetof(Re3PixelService,sample_litter)+sizeof(api->sample_litter) || !api->sample_litter || api->setting(api->user,22)!=1)return;
    CVector axis=CTimeCycle::GetSunDirection();if(axis.z<0)axis=-axis;
    const CVector origin=position+CVector(0,0,.05f);
    const float visible=CWorld::GetIsLineOfSightClear(origin,origin+axis*150,true,false,false,true,true,true)?1.f:0.f;
    const float point[]={position.x,position.y,position.z};float rgb[3]{};
    if(api->sample_litter(api->user,point,visible,rgb)){
        r=uint8(r*std::clamp(rgb[0],0.f,1.f));g=uint8(g*std::clamp(rgb[1],0.f,1.f));b=uint8(b*std::clamp(rgb[2],0.f,1.f));
    }
}
void Re3PixelHostInit(){
    pixelSuspended = std::getenv("GTA_COLLECTION_PIXEL") && !CollectionFeatures::Enabled("GTA_COLLECTION_PIXEL");
    rw::d3d::re3PixelDepthProvider=Depth;rw::d3d::re3PixelReleaseProvider=Release;}
static bool weatherFog,weatherRain;
bool Re3PixelFog(){return weatherFog;}
bool Re3PixelRain(){return weatherRain;}
// Copy the provider's routing table once for the frame. Never cache a
// service pointer across a live detach or ask the registry per particle.
static unsigned char particleKinds[MAX_PARTICLES];
static void ParticlePolicy(const Re3PixelService* api){
    const bool routed=api && api->setting(api->user,RE3_PIXEL_PARTICLE_KIND-1)==1;
    const bool legacy=api && !routed && api->setting(api->user,22)==1;
    for(int i=0;i<MAX_PARTICLES;i++){
        int kind=0;
        if(routed)kind=int(api->setting(api->user,RE3_PIXEL_PARTICLE_KIND+i));
        else if(legacy){
            if(i==PARTICLE_FLAME || i==PARTICLE_CARFLAME || i==PARTICLE_FIREBALL)kind=1;
            if(i>=PARTICLE_EXPLOSION_MEDIUM && i<=PARTICLE_EXPLOSION_LFAST)kind=2;
            if(kind && Gta2kReferenceFireProfile(tParticleType(i)))kind=0;
        }
        particleKinds[i]=kind>=1 && kind<=5?kind:0;
    }
}
int Re3PixelParticleKind(int type){
    return type>=0 && type<MAX_PARTICLES?particleKinds[type]:0;
}
bool Re3PixelWaterEnabled(){const auto* api=Service();return api && api->setting(api->user,0)!=0;}
bool Re3PixelStormEnabled(){
    const auto* api=Service();
    return api && api->setting(api->user,RE3_PIXEL_STORM)==1;
}
static void WeatherPass(bool fog,bool rain){
    weatherFog=fog;weatherRain=rain;
    rw::d3d::setPixelWeatherFog(fog);
}
void Re3PixelBeginWorld(){
    ParticlePolicy(nullptr);
    WeatherPass(false,false);
    submittedMaterials.clear();submittedMaterialSet.clear();collectingMaterials=false;
    rw::d3d::gta2kWorldPrelight=1;
    if(const auto* api=Bind(true)){
        collectingMaterials=Re3PixelUsesSurface();
        if(Gta2kTimecycle==0 && !CWeather::LightningFlash)rw::d3d::gta2kWorldPrelight=api->setting(api->user,17);
        api->begin_world(api->user);
        ParticlePolicy(api);
        WeatherPass(api->setting(api->user,RE3_PIXEL_HANDLES_FOG)==1,
                    api->setting(api->user,RE3_PIXEL_HANDLES_RAIN)==1);
        // Collect authored fixtures once, independent of model streaming and
        // the legacy near-light list. Dynamic vehicle/effect lights remain in
        // that list; native fixture submissions are suppressed below.
        if(collectingMaterials){
            // Thousands of authored fixtures share an unchanged camera and
            // weather snapshot. Bind once before visiting the native pools.
            fixtureLightSubmission=api;
            const float night=NightFixtureIntensity();
            auto gather=[night](auto* pool){
                VisitPixelPool(pool,[night](CEntity* entity){
                        // Most entities have no fixtures. Avoid classifying their
                        // model name and entering a scoped light context.
                        auto* model=CModelInfo::GetModelInfo(entity->GetModelIndex());
                        if(model && model->GetNum2dEffects())entity->ProcessPixelLights();
                        if(night>0.f && entity->IsBuilding() &&
                           entity->GetModelIndex()==StadiumModel)
                            SubmitStadiumFloodlights(entity,night);
                });
            };
            gather(CPools::GetBuildingPool());gather(CPools::GetTreadablePool());
            gather(CPools::GetDummyPool());gather(CPools::GetObjectPool());
            fixtureLightSubmission=nullptr;
        }
    }
}
bool Re3PixelReplaceBeam(CEntity* entity){
    if(!entity)return false;const auto* model=CModelInfo::GetModelInfo(entity->GetModelIndex());
    if(!model || std::strcmp(const_cast<CBaseModelInfo*>(model)->GetModelName(),"com_spotbeams"))return false;
    const auto* api=Service();return api && api->setting(api->user,18)==1;
}
void Re3PixelBackground(){if(const auto* api=Bind())api->background(api->user);}
namespace {
uint32_t CaptureEmission(void*,void* target){
    if(!target || !Scene.camera || Gta2kTimecycle!=0 || CWeather::LightningFlash)return 0;
    auto* device=rw::d3d::d3ddevice;IDirect3DSurface9* previous=nullptr;
    if(!device || FAILED(device->GetRenderTarget(0,&previous)))return 0;
    rw::d3d::flushCache();
    if(FAILED(device->SetRenderTarget(0,static_cast<IDirect3DSurface9*>(target)))){previous->Release();return 0;}
    device->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0);
    std::array<uint32,7> saved{};for(unsigned i=0;i<7;++i)saved[i]=rw::GetRenderState(stateNames[i]);
    const float gain=rw::d3d::gta2kWorldPrelight;rw::d3d::gta2kWorldPrelight=1;
    rw::SetRenderState(rw::ZTESTENABLE,TRUE);rw::SetRenderState(rw::ZWRITEENABLE,FALSE);
    rw::SetRenderState(rw::FOGENABLE,FALSE);rw::SetRenderState(rw::SRCBLEND,rw::BLENDSRCALPHA);
    rw::SetRenderState(rw::DESTBLEND,rw::BLENDINVSRCALPHA);
    auto* pool=CPools::GetBuildingPool();
    if(pool)for(int i=0;i<pool->GetSize();++i){auto* e=pool->GetSlot(i);if(Re3PixelIsWindowOverlay(e))Draw(e,Scene.camera);}
    rw::d3d::gta2kWorldPrelight=gain;
    for(unsigned i=0;i<7;++i)rw::SetRenderState(stateNames[i],saved[i]);
    rw::d3d::flushCache();const auto result=device->SetRenderTarget(0,previous);previous->Release();
    return SUCCEEDED(result)?1:0;
}

// One opaque material replay, with three MRT outputs. It uses current native
// transforms and skin matrices and the original depth, never guessed screen RGB.
// Translucent glass/water retains its native path; cutout alpha is sampled.
static int FixtureModel(CEntity* entity){
    if(!entity)return -1;
    const int id=entity->GetModelIndex();
    // Match the native streetlight damage and tilt checks in both passes.
    if(id==1393 && (entity->bRenderDamaged || !entity->bIsVisible || entity->GetUp().z<.96f ||
       _stricmp(CModelInfo::GetModelInfo(id)->GetModelName(),"lamppost1")))return -1;
    return id;
}
// Only the material replay writes vertex c240/c241 inside the mesh loop.
// librw's material and fog updates use c12-c14, and facade data is pixel-stage.
struct MaterialConstants {
    float previous[2][4];
    bool valid=false;
    void Upload(IDirect3DDevice9* device,const float (&data)[2][4],bool reuse){
        if(reuse && valid && std::memcmp(data,previous,sizeof(data))==0)return;
        const auto result=device->SetVertexShaderConstantF(240,&data[0][0],2);
        valid=reuse && SUCCEEDED(result);
        if(valid)std::memcpy(previous,data,sizeof(data));
    }
};
struct MaterialCapture {
    const Re3PixelMaterialCapture& request;
    const float night;
    unsigned meshes=0;
    bool emission=false;
    CVector windowTint{1.f,1.f,1.f};
    CEntity* facade=nullptr;
    bool facadeAtlasActive=false;
    bool vehicle=false, wreck=false;
    int model=-1;
    bool actor=false;
    int ambientState=-1;
    void Atomic(rw::Atomic* atomic){
        if(!atomic || !(atomic->getFlags()&rw::Atomic::RENDER) || !atomic->geometry || !atomic->getFrame())return;
        auto* pipeline=atomic->getPipeline();if(!pipeline)return;
        pipeline->instance(atomic);
        auto* geometry=atomic->geometry;
        auto* header=static_cast<rw::d3d9::InstanceDataHeader*>(geometry->instData);
        if(!header || header->platform!=rw::PLATFORM_D3D9)return;
        auto* device=rw::d3d::d3ddevice;
        rw::d3d::setStreamSource(0,header->vertexStream[0].vertexBuffer,0,header->vertexStream[0].stride);
        rw::d3d::setIndices(header->indexBuffer);rw::d3d::setVertexDeclaration(header->vertexDeclaration);
        // Native SetupLighting can leave the last drawn ped or vehicle's
        // boosted ambient on the world. Match its category per receiver
        // without relying on draw order or changing the native light.
        const bool lit=(geometry->flags&rw::Geometry::LIGHT)!=0;
        const int state=lit?(actor?2:1):0;
        if(ambientState!=state){
            const auto& light=actor?AmbientLightColourForFrame_PedsCarsAndObjects:AmbientLightColourForFrame;
            const float ambient[]={lit?light.red:0.f,lit?light.green:0.f,lit?light.blue:0.f,0};
            device->SetVertexShaderConstantF(15,ambient,1);ambientState=state;
        }
        rw::d3d::uploadMatrices(atomic->getFrame()->getLTM());
        const bool skin=rw::Skin::get(geometry)!=nullptr;
        if(skin)rw::d3d9::uploadSkinMatrices(atomic);
        rw::d3d::setVertexShader(skin?request.skin_shader:request.static_shader);
        rw::d3d::setPixelShader(request.pixel_shader);
        if(emission){
            const float window[]={windowTint.x,windowTint.y,windowTint.z,night};
            device->SetVertexShaderConstantF(242,window,1);
        }
        // Start fresh after every shader switch and skin/matrix upload.
        MaterialConstants constants;
        const bool reuse=Re3View.classic && header->numMeshes>1;
        for(unsigned i=0;i<header->numMeshes;++i){
            auto& mesh=header->inst[i];auto* material=mesh.material;
            if(!material || material->color.alpha<250 || Re3PixelSkipLightCard(material->texture?material->texture->name:nullptr,model))continue;
            rw::d3d::setMaterial(geometry->flags,material->color,material->surfaceProps);
            rw::d3d::setTexture(0,material->texture);
            const float sign=material->texture && night>0?SignEmission(material->texture->name,model)*night:0;
            if(facadeAtlasActive)Re3PixelFacadeMaterial(material->texture,!sign?facade:nullptr,night);
            // Missing NORMAL semantics do not yield a reliable zero on D3D9.
            // Explicitly select derivative normals for legacy prelit world meshes.
            const float coat=vehicle && !wreck && std::isfinite(material->surfaceProps.specular) ?
                std::clamp(material->surfaceProps.specular,0.f,1.f):0.f;
            const float data[][4]={
                {emission?1.f:request.prelight_gain,emission?1.f:0.f,material->texture?1.f:0.f,sign},
                {request.ambient_gain,(geometry->flags&rw::Geometry::NORMALS)?1.f:0.f,
                 material->texture && !_stricmp(material->texture->name,"neonwhite64")?1.f:0.f,vehicle?1.f+coat:0.f}};
            constants.Upload(device,data,reuse);
            rw::d3d::flushCache();
            // The native texture binder may restore fixed-function alpha
            // state. This pass uses an HLSL clip and writes all MRTs opaquely.
            device->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE);
            device->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);
            if(SUCCEEDED(device->DrawIndexedPrimitive(static_cast<D3DPRIMITIVETYPE>(header->primType),mesh.baseIndex,0,mesh.numVertices,mesh.startIndex,mesh.numPrimitives)))++meshes;
        }
    }
    void Entity(CEntity* entity){
        if(!entity || !entity->m_rwObject || !entity->bIsVisible || Re3PixelReplaceBeam(entity))return;
        const auto p=entity->GetBoundCentre();const float r=entity->GetBoundRadius();
        if(!std::isfinite(r+p.x+p.y+p.z) || r<=0)return;
        const rw::Sphere bounds{{p.x,p.y,p.z},r};
        if(Scene.camera->frustumTestSphere(&bounds)==rw::Camera::SPHEREOUTSIDE)return;
        emission=Re3PixelIsWindowOverlay(entity);
        if(emission)windowTint=Re3PixelWindowTint(entity);
        facade=emission?nullptr:entity;
        vehicle=entity->IsVehicle();
        actor=vehicle || entity->IsPed();
        wreck=vehicle && (entity->bRenderScorched || entity->GetStatus()==STATUS_WRECKED);
        model=FixtureModel(entity);
        if(RwObjectGetType(entity->m_rwObject)==rpATOMIC)Atomic(reinterpret_cast<rw::Atomic*>(entity->m_rwObject));
        else if(RwObjectGetType(entity->m_rwObject)==rpCLUMP)
            RpClumpForAllAtomics(reinterpret_cast<rw::Clump*>(entity->m_rwObject),[](RpAtomic* atomic,void* context){static_cast<MaterialCapture*>(context)->Atomic(atomic);return atomic;},this);
    }
    template<class Pool> void PoolEntities(Pool* pool){if(pool)for(int i=0;i<pool->GetSize();++i)Entity(pool->GetSlot(i));}
};
uint32_t CaptureMaterials(void*,const Re3PixelMaterialCapture* request){
    if(!request || request->size<sizeof(*request) || !Scene.camera || !Scene.world || !request->static_shader || !request->skin_shader || !request->pixel_shader)return 0;
    auto* device=rw::d3d::d3ddevice;if(!device)return 0;
    D3DCAPS9 caps{};if(FAILED(device->GetDeviceCaps(&caps)) || caps.NumSimultaneousRTs<3)return 0;
    IDirect3DStateBlock9* state=nullptr;IDirect3DSurface9* previous[4]{};
    rw::d3d::flushCache();
    if(FAILED(device->CreateStateBlock(D3DSBT_ALL,&state)))return 0;
    if(FAILED(state->Capture())){state->Release();return 0;}
    const unsigned slots=caps.NumSimultaneousRTs<4?caps.NumSimultaneousRTs:4;
    for(unsigned i=0;i<slots;++i){
        const auto hr=device->GetRenderTarget(i,&previous[i]);
        if(FAILED(hr) && (!i || hr!=D3DERR_NOTFOUND)){
            for(auto* surface:previous)if(surface)surface->Release();
            state->Release();return 0;
        }
    }
    bool okay=true;
    for(unsigned i=0;i<3;++i)okay=okay && request->targets[i] && SUCCEEDED(device->SetRenderTarget(i,static_cast<IDirect3DSurface9*>(request->targets[i])));
    if(okay && slots==4)okay=SUCCEEDED(device->SetRenderTarget(3,nullptr));
    if(okay)okay=SUCCEEDED(device->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0));
    MaterialCapture capture{*request,NightFixtureIntensity()};
    if(okay)rw::d3d::re3PixelMaterialReplay([](void* context){
        auto& capture=*static_cast<MaterialCapture*>(context);
        auto* device=rw::d3d::d3ddevice;
        rw::SetRenderState(rw::ZTESTENABLE,TRUE);rw::SetRenderState(rw::ZWRITEENABLE,FALSE);
        rw::SetRenderState(rw::VERTEXALPHA,FALSE);rw::SetRenderState(rw::FOGENABLE,FALSE);
        rw::d3d::flushCache();
        const auto& eye=Scene.camera->getFrame()->getLTM()->pos;
        const float camera[]={eye.x,eye.y,eye.z,0};
        device->SetPixelShaderConstantF(20,camera,1);
        Re3PixelFacadeAtlasScope atlas(capture.night>0);
        capture.facadeAtlasActive=atlas.active;
        Re3PixelFacadeMaterial(nullptr,nullptr,0);
        device->SetRenderState(D3DRS_ZFUNC,D3DCMP_EQUAL);
        device->SetRenderState(D3DRS_COLORWRITEENABLE,15);
        device->SetRenderState(D3DRS_COLORWRITEENABLE1,15);
        device->SetRenderState(D3DRS_COLORWRITEENABLE2,15);
        for(auto* entity:submittedMaterials)capture.Entity(entity);
    },&capture);
    for(unsigned i=0;i<slots;++i){
        if(FAILED(device->SetRenderTarget(i,previous[i])))okay=false;
        if(previous[i])previous[i]->Release();
    }
    if(FAILED(state->Apply()))okay=false;
    state->Release();return okay && capture.meshes?1:0;
}
}
void Re3PixelSelectWorldEmission(CEntity* entity){
    rw::d3d::gta2kWorldEmission=Re3PixelIsWindowOverlay(entity);
    selectedWorldModel=FixtureModel(entity);
    if(collectingMaterials && !capturing && entity && entity->m_rwObject &&
       submittedMaterialSet.insert(entity).second)
        submittedMaterials.push_back(entity);
}
int Re3PixelWorldModel(){return selectedWorldModel;}
bool Re3PixelSkipLightCard(const char* texture,int model){
    // Reviewed Broadway white64 components are decorative billboard cones.
    // They darken opaque panels in the sorted pass. Physical lamps supply
    // surface lighting; unrelated white walls, windows and floor overlays stay.
    return (model==1630 || model==1631 || model==1720) && texture && !_stricmp(texture,"white64") && Re3PixelUsesSurface();
}
void Re3PixelForwardSign(const char* texture,unsigned char r,unsigned char g,unsigned char b,int model){
    const float emission=SignEmission(texture,model)*NightFixtureIntensity();
    if(!emission || !Re3PixelUsesSurface())return;
    auto* device=rw::d3d::d3ddevice;
    if(!signShader && FAILED(device->CreatePixelShader(reinterpret_cast<const DWORD*>(Gta2kPixelSignBytecode),&signShader)))return;
    if(!signVertexShader && FAILED(device->CreateVertexShader(reinterpret_cast<const DWORD*>(Gta2kPixelSignVertexBytecode),&signVertexShader)))return;
    // Transparent lettering is deliberately rendered in the native sorted
    // pass. Keep its texture/vertex alpha, distance fade and fog there.
    const float material[]={r/255.f,g/255.f,b/255.f,emission};
    rw::d3d::setVertexShader(signVertexShader);
    rw::d3d::setPixelShader(signShader);
    const float tint[]={!_stricmp(texture,"neonwhite64")?1.f:0.f,0,0,0};
    device->SetPixelShaderConstantF(31,tint,1);
    device->SetPixelShaderConstantF(30,material,1);
}

bool Re3PixelHideClouds(){const auto* api=Service();return api && api->hide_clouds(api->user)!=0;}
bool Re3PixelSkyBodies(){const auto* api=Service();return api && api->setting(api->user,23)==1;}
void Re3PixelResetLights(){if(const auto* api=Service())api->reset_lights(api->user);}
void Re3PixelLight(unsigned char type,const CVector& position,const CVector& direction,float radius,float red,float green,float blue){
    if(Re3PixelNativeFixture && Re3PixelUsesSurface())return;
    if(type!=CPointLights::LIGHT_POINT && type!=CPointLights::LIGHT_DIRECTIONAL)return;
    if(const auto* api=fixtureLightSubmission?fixtureLightSubmission:Bind()){
        const float p[]={position.x,position.y,position.z},d[]={direction.x,direction.y,direction.z};
        api->light(api->user,type==CPointLights::LIGHT_POINT?0u:1u,p,d,radius,red,green,blue);
    }
}
void Re3PixelRender(){WeatherPass(false,false);if(const auto* api=Bind())api->render(api->user);BetaAO::Render();}
unsigned CollectionBetaAoFrames(){return BetaAO::frames;}
bool CollectionPixelMatches(bool enabled){
    if(pixelSuspended==enabled)return false;
    const auto* api=Service();
    return enabled ? api && api->setting(api->user,0)!=0 : !api;
}
bool CollectionBetaAoSupported(){
    return BetaAO::Supported();
}
void Re3PixelSurface(){
    collectingMaterials=false;
    if(const auto* api=Bind())if(api->size>=offsetof(Re3PixelService,surface)+sizeof(api->surface) && api->surface){
        api->surface(api->user);
        ParticlePolicy(api);
    }
}
bool Re3PixelAirVelocity(const CVector* position,CVector& velocity){
    const auto* api=Service();
    if(!api || api->size<offsetof(Re3PixelService,air)+sizeof(api->air) || !api->air)return false;
    float point[3]{},v[3]{};
    if(position){point[0]=position->x;point[1]=position->y;point[2]=position->z;}
    if(!api->air(api->user,position?point:nullptr,v))return false;
    velocity=CVector(v[0],v[1],v[2]);
    return true;
}
bool Re3PixelSmoke(const Re3PixelPuff* p,unsigned count){
    const auto* api=Service();
    return api && api->size>=offsetof(Re3PixelService,smoke)+sizeof(api->smoke) &&
           api->smoke && api->smoke(api->user,p,count)!=0;
}
bool Re3PixelUsesSurface(){const auto* api=Service();return api && api->size>=offsetof(Re3PixelService,surface)+sizeof(api->surface) && api->surface && api->setting(api->user,22)==1;}
void Re3PixelBeginCoronas(){if(const auto* api=Service())if(api->size>=offsetof(Re3PixelService,sample_litter) && api->begin_coronas && api->end_coronas){rw::d3d::flushCache();api->begin_coronas(api->user);}}
void Re3PixelEndCoronas(){if(const auto* api=Service())if(api->size>=offsetof(Re3PixelService,sample_litter) && api->begin_coronas && api->end_coronas){rw::d3d::flushCache();api->end_coronas(api->user);}}

bool gta2k::pixel::UsesAuthoredSun(){return Re3PixelSkyBodies();}

namespace CollectionShadows {
bool PixelEnabled(){
    const auto* api=Service();
    return api && api->setting && api->setting(api->user,0)!=0;
}
}
bool CollectionPixelToggle(bool enabled){
    const bool before=pixelSuspended;
    pixelSuspended=false;
    const auto* api=Service();
    if(!api || !api->set_setting(api->user,0,enabled?1.f:0.f)){pixelSuspended=before;return false;}
    Re3PixelSuspend(!enabled);
    return true;
}
void Re3PixelSuspend(bool value){
    if(value && !pixelSuspended){ParticlePolicy(nullptr);Release();}
    pixelSuspended=value;
}
#else
#include "common.h"
#include "PixelHost.h"
#include "CollectionFeatures.h"

int Re3PixelWorldModel(){return -1;}
bool Re3PixelSkipLightCard(const char*,int){return false;}
void Re3PixelForwardSign(const char*,unsigned char,unsigned char,unsigned char,int){}
bool Re3PixelSkyBodies(){
    return false;
}
bool Re3PixelReplaceBeam(CEntity*){return false;}
void Re3PixelSelectWorldEmission(CEntity* entity){
    (void)entity;
}
void Re3PixelWaterColour(unsigned char&,unsigned char&,unsigned char&){}
void Re3PixelLitterColour(const CVector&,unsigned char&,unsigned char&,unsigned char&){}
void Re3PixelHostInit(){}
void Re3PixelBeginWorld(){
}
void Re3PixelBackground(){}
bool Re3PixelHideClouds(){
    return false;
}
void Re3PixelResetLights(){
}
void Re3PixelLight(unsigned char type,const CVector& position,const CVector& direction,float radius,
                  float red,float green,float blue){
}
void Re3PixelRender(){
}
void Re3PixelSurface(){}
void Re3PixelBeginCoronas(){}
void Re3PixelEndCoronas(){}
bool Re3PixelUsesSurface(){return false;}
int Re3PixelParticleKind(int){return 0;}

void Re3PixelSuspend(bool){}
#endif
