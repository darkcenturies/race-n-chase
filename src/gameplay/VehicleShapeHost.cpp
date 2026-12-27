#include "common.h"
#include "VehicleShapeHost.h"
#include "CollectionFeatures.h"
#include "VehicleShapeService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Automobile.h"
#include "ModelIndices.h"
#include "ColModel.h"
#include "Timer.h"
#include "NodeName.h"
#include "World.h"
#include "PlayerPed.h"
#include "VehicleShapeMesh.h"
#include <array>
#include <cstring>
#include <unordered_map>
#include <vector>
#include <string>
#include <cmath>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;

namespace {
bool suspended=false;
const Re3VehicleShapeService* Service(){
    if(!CollectionFeatures::DeformationPack())return nullptr;
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* api=static_cast<const Re3VehicleShapeService*>(host->service("gta2k-vehicle-deformation",1));
    return api && api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
using Vec=Re3ShapeVector;
Vec operator+(Vec a,Vec b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Vec operator-(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
float Length(Vec a){return std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z);}
bool Finite(Vec a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
Vec Unit(Vec a){const auto length=Length(a);return length>1.e-6f && Finite(a)?Vec{a.x/length,a.y/length,a.z/length}:Vec{};}
Vec Vector(const CVector& v){return {v.x,v.y,v.z};}
Vec Vector(const rw::V3d& v){return {v.x,v.y,v.z};}
CVector Native(Vec v){return {v.x,v.y,v.z};}
constexpr unsigned MaxCars=128,MaxVertices=500000,MaxMeshVertices=20000;
unsigned ownedVertices=0;
struct Mesh {RpAtomic* atomic;RpGeometry* original;RpGeometry* owned;};
struct State {
    std::vector<Mesh> meshes;
    Re3ShapeImpact pending{};
    uint32 frame=0;
    float impulse=0;
    RpClump* clump=nullptr;
};
std::unordered_map<CEntity*,State> states;
bool Body(RpAtomic* atomic,RwFrame* root){
    const auto* api=Service();if(!api)return false;std::string names;
    for(auto* f=RpAtomicGetFrame(atomic);f && f!=root;f=RwFrameGetParent(f)){
        const char* name=GetFrameNodeName(f);
        if(name){names+=name;names+='\n';}
    }
    auto* geo=RpAtomicGetGeometry(atomic);
    return api->part(api->user,names.c_str()) && geo && !(geo->flags&rw::Geometry::NATIVE) && geo->numMorphTargets==1 &&
        geo->numVertices>0 && geo->numVertices<=MaxMeshVertices && geo->morphTargets[0].vertices &&
        !RpSkinGeometryGetSkin(geo);
}
// These cars use ordinary unskinned CPU geometry. Keep material references
// (including reflection extensions) and allocate fresh vertex/index buffers.
RpGeometry* Copy(RpGeometry* src){
    if(!src || src->numTriangles<0 || (src->numTriangles && !src->triangles) ||
       src->numTexCoordSets<0 || src->numTexCoordSets>8)return nullptr;
    for(int i=0;i<src->numTexCoordSets;++i)if(!src->texCoords[i])return nullptr;
    const auto flags=(src->flags&~rw::Geometry::NATIVEINSTANCE)|(src->numTexCoordSets<<16);
    auto* dst=rw::Geometry::create(src->numVertices,src->numTriangles,flags);
    if(!dst)return nullptr;
    const auto vertices=src->numVertices;
    memcpy(dst->morphTargets[0].vertices,src->morphTargets[0].vertices,vertices*sizeof(rw::V3d));
    if(src->morphTargets[0].normals)
        memcpy(dst->morphTargets[0].normals,src->morphTargets[0].normals,vertices*sizeof(rw::V3d));
    if(src->colors)memcpy(dst->colors,src->colors,vertices*sizeof(rw::RGBA));
    for(int i=0;i<src->numTexCoordSets;++i)
        memcpy(dst->texCoords[i],src->texCoords[i],vertices*sizeof(rw::TexCoords));
    memcpy(dst->triangles,src->triangles,src->numTriangles*sizeof(rw::Triangle));
    for(int i=0;i<src->matList.numMaterials;++i)if(dst->matList.appendMaterial(src->matList.materials[i])<0){dst->destroy();return nullptr;}
    dst->morphTargets[0].boundingSphere=src->morphTargets[0].boundingSphere;
    if(!Re3VehicleCopyMeshes(src,dst)){dst->destroy();return nullptr;}
    dst->unlock();
    return dst;
}
// Recompute affected lighting while preserving original hard-edge and UV-seam
// smoothing groups. A quantized original position/normal identifies a group.
using NormalKey=std::array<int,6>;
struct KeyHash {size_t operator()(const NormalKey& a)const{size_t h=0;for(auto x:a)h=h*16777619u^size_t(x);return h;}};
std::vector<rw::V3d> Normals(RpGeometry* geo,RpGeometry* original,const rw::V3d* vertices){
    auto* dst=geo->morphTargets[0].normals;
    auto* normal=original->morphTargets[0].normals;
    if(!dst || !normal)return {};
    std::vector<rw::V3d> result(geo->numVertices);
    auto* base=original->morphTargets[0].vertices;
    std::vector<Vec> sums(geo->numVertices);
    for(int i=0;i<geo->numTriangles;++i){
        const auto& t=geo->triangles[i];
        if(t.v[0]>=geo->numVertices || t.v[1]>=geo->numVertices || t.v[2]>=geo->numVertices)continue;
        const Vec a=Vector(vertices[t.v[1]])-Vector(vertices[t.v[0]]),b=Vector(vertices[t.v[2]])-Vector(vertices[t.v[0]]);
        const Vec cross{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
        for(int j=0;j<3;++j)sums[t.v[j]]=sums[t.v[j]]+cross;
    }
    std::vector<NormalKey> keys(geo->numVertices);
    std::unordered_map<NormalKey,Vec,KeyHash> groups;
    for(int i=0;i<geo->numVertices;++i){
        auto& key=keys[i];const float values[]={base[i].x,base[i].y,base[i].z,normal[i].x,normal[i].y,normal[i].z};
        for(int j=0;j<6;++j)key[j]=int(std::lround(values[j]*10000));
        groups[key]=groups[key]+sums[i];
    }
    for(int i=0;i<geo->numVertices;++i){
        auto n=Unit(groups[keys[i]]);
        if(Length(n)==0)n=Vector(normal[i]);
        result[i]={n.x,n.y,n.z};
    }
    return result;
}
struct Context {State* state;CMatrix inverse;bool changed=false;};
RpAtomic* Dent(RpAtomic* atomic,void* data){
    auto& ctx=*static_cast<Context*>(data);
    if(!Body(atomic,RpClumpGetFrame(ctx.state->clump)))return atomic;
    auto* geometry=RpAtomicGetGeometry(atomic);
    Mesh* mesh=nullptr;
    for(auto& entry:ctx.state->meshes)if(entry.atomic==atomic){mesh=&entry;break;}
    auto* original=mesh?mesh->original:geometry;
    CMatrix world(RwFrameGetLTM(RpAtomicGetFrame(atomic)));
    const CMatrix toCar=ctx.inverse*world;
    // CMatrix::Invert assumes an orthonormal frame. Skip scaled custom parts.
    if(!Finite(Vector(toCar.GetPosition())) ||
       !Finite(Vector(toCar.GetRight())) ||
       !Finite(Vector(toCar.GetForward())) ||
       !Finite(Vector(toCar.GetUp())) ||
       std::abs(toCar.GetRight().MagnitudeSqr()-1)>.01f ||
       std::abs(toCar.GetForward().MagnitudeSqr()-1)>.01f ||
       std::abs(toCar.GetUp().MagnitudeSqr()-1)>.01f ||
       std::abs(DotProduct(toCar.GetRight(),toCar.GetForward()))>.01f ||
       std::abs(DotProduct(toCar.GetRight(),toCar.GetUp()))>.01f ||
       std::abs(DotProduct(toCar.GetForward(),toCar.GetUp()))>.01f)return atomic;
    const CMatrix fromCar=Invert(toCar);
    const auto* base=original->morphTargets[0].vertices;
    auto* vertices=geometry->morphTargets[0].vertices;
    const auto* api=Service();if(!api)return atomic;
    std::vector<Vec> first(geometry->numVertices),current(geometry->numVertices),result(geometry->numVertices);
    std::vector<rw::V3d> changed(geometry->numVertices);
    for(int i=0;i<geometry->numVertices;++i){
        first[i]=Vector(toCar*Native(Vector(base[i])));current[i]=Vector(toCar*Native(Vector(vertices[i])));
    }
    if(!api->displace(api->user,&ctx.state->pending,first.data(),current.data(),result.data(),uint32_t(result.size())))return atomic;
    for(int i=0;i<geometry->numVertices;++i){
        if(!Finite(result[i]))return atomic;
        const auto local=fromCar*Native(result[i]);changed[i]={local.x,local.y,local.z};
    }
    const auto normals=Normals(geometry,original,changed.data());
    if(!mesh){
        if(ownedVertices+geometry->numVertices>MaxVertices)return atomic;
        auto* copy=Copy(geometry);if(!copy)return atomic;
        try {ctx.state->meshes.push_back({atomic,geometry,copy});}catch(...){copy->destroy();throw;}
        geometry->addRef();atomic->setGeometry(copy,0);copy->destroy();
        mesh=&ctx.state->meshes.back();
        ownedVertices+=geometry->numVertices;geometry=copy;
    }
    geometry->lock(rw::Geometry::LOCKVERTICES|rw::Geometry::LOCKNORMALS);
    memcpy(geometry->morphTargets[0].vertices,changed.data(),changed.size()*sizeof(rw::V3d));
    if(!normals.empty())memcpy(geometry->morphTargets[0].normals,normals.data(),normals.size()*sizeof(rw::V3d));
    geometry->calculateBoundingSphere();geometry->unlock();
    // setGeometry releases its previous reference before acquiring the new one.
    geometry->addRef();atomic->setGeometry(geometry,0);geometry->destroy();
    ctx.changed=true;
    return atomic;
}
}
// Keep original materials and the imported BinMesh topology for per-car glass.
RpGeometry* Re3CopyVehicleGeometry(RpGeometry* source) { return Copy(source); }

void Re3VehicleShapeContact(CPhysical* physical,const CVector& point,const CVector& normal,float impulse,CEntity* other) try {
    const auto* api=Service();if(!api || suspended || !api->enabled(api->user) || !physical || !physical->IsVehicle())return;
    auto& car=*static_cast<CVehicle*>(physical);
    if(!car.m_rwObject || RwObjectGetType(car.m_rwObject)!=rpCLUMP)return;
    uint32_t flags=car.IsCar()?RE3_SHAPE_ROAD_CAR:0;
    if(car.bCanBeDamaged && !car.bCollisionProof && car.GetStatus()!=STATUS_WRECKED)flags|=RE3_SHAPE_DAMAGE_ALLOWED;
    if(car.bOnlyDamagedByPlayer)flags|=RE3_SHAPE_PLAYER_ONLY;
    if(other==FindPlayerPed() || other==FindPlayerVehicle())flags|=RE3_SHAPE_PLAYER_CAUSED;
    if(other && other->IsBuilding())flags|=RE3_SHAPE_BUILDING;
    const CVector local=MultiplyInverse(car.GetMatrix(),point);
    const CVector localNormal(DotProduct(normal,car.GetRight()),DotProduct(normal,car.GetForward()),DotProduct(normal,car.GetUp()));
    const auto* col=car.GetColModel();if(!col)return;
    const CVector centre=(col->boundingBox.min+col->boundingBox.max)*.5f;
    const CVector halfSize=(col->boundingBox.max-col->boundingBox.min)*.5f;
    const Re3ShapeContact contact{sizeof(Re3ShapeContact),flags,car.GetModelIndex(),Vector(local),Vector(localNormal),Vector(centre),Vector(halfSize),impulse,car.m_fMass,DotProduct(normal,car.GetUp())};
    Re3ShapeImpact hit{};if(!api->contact(api->user,&contact,&hit) || hit.depth<=0)return;
    auto found=states.find(&car);
    if(found==states.end() && states.size()>=MaxCars)return;
    auto& state=states[&car];
    if(state.pending.depth>0 && impulse<state.impulse)return;
    state.pending=hit;state.impulse=impulse;state.frame=CTimer::GetFrameCounter();state.clump=(RpClump*)car.m_rwObject;
} catch(const std::exception&){}
void Re3VehicleShapeApply(CAutomobile& car) try {
    const auto found=states.find(&car);if(found==states.end())return;
    auto& state=found->second;
    if(!Re3VehicleShapeEnabled()){Re3VehicleShapeReset(&car);return;}
    if(state.pending.depth<=0)return;
    if(car.m_rwObject==(RwObject*)state.clump){
        // Use the same RW root as the component LTMs; the physical matrix can
        // be one simulation update ahead of the rendered root during damage.
        CMatrix root(RwFrameGetLTM(RpClumpGetFrame(state.clump)));
        Context ctx{&state,Invert(root)};
        RpClumpForAllAtomics(state.clump,Dent,&ctx);
    }
    state.pending={};
    if(state.meshes.empty())states.erase(found);
} catch(const std::exception&){}
void Re3VehicleShapeReset(CEntity* car){
    const auto found=states.find(car);if(found==states.end())return;
    for(auto& mesh:found->second.meshes){
        // Called before DeleteRwObject; Fix and toggle-off also restore here.
        mesh.atomic->setGeometry(mesh.original,0);
        ownedVertices-=mesh.original->numVertices;
        mesh.original->destroy();
    }
    states.erase(found);
}
bool Re3VehicleShapeEnabled(){const auto* api=Service();return !suspended && api && api->enabled(api->user);}
void Re3VehicleShapeShutdown(){while(!states.empty())Re3VehicleShapeReset(states.begin()->first);}
bool Re3VehicleShapeSuspended(){return suspended;}
void Re3VehicleShapeSuspend(bool value){suspended=value;if(value)Re3VehicleShapeShutdown();}
void Re3VehicleShapeConfigure(bool enabled){
    const auto* api=Service();if(api)api->configure(api->user,enabled);
    if(!enabled)Re3VehicleShapeShutdown();
}
bool Re3VehicleWheelDetaches(float impulse,float multiplier,bool vehicle,float other){
    const auto* api=Service();return api && !suspended?api->detach_wheel(api->user,impulse,multiplier,vehicle,other)!=0:
        impulse*multiplier>900.f || (vehicle && (impulse+other)*multiplier>1000.f);
}
