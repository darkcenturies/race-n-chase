#include "common.h"
#include "PixelHost.h"
#include "ModData.h"
#include <string_view>
#include <limits>
#include "PixelHostScene.h"
#include "../../vendor/librw/src/PixelBuildingSurface.h"
#include "Camera.h"
#include "Clock.h"
#include "Coronas.h"
#include "Draw.h"
#include "EffectsHost.h"
#include "ModelIndices.h"
#include "ModelInfo.h"
#include "PointLights.h"
#include "Sprite.h"
#include "Timecycle.h"
#include "Timer.h"
#include "Vehicle.h"
#include "Weather.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iterator>

namespace gta2k::pixel {
static WindowAppearance WindowForModel(const char* name)
{
    static const auto windows=[] {
        std::map<std::string,WindowAppearance,std::less<>> result;
        for (const auto& row : ModData::Rows("world")) {
            if (row.size()!=6 || row[0]!="overlay" || row[1].empty()) continue;
            WindowColor color{};
            if (ModData::Number(row[2],color.red) && ModData::Number(row[3],color.green) &&
                ModData::Number(row[4],color.blue) && (row[5]=="0" || row[5]=="1"))
                result[row[1]]={true,color,row[5]=="1"};
        }
        return result;
    }();
    const auto it=windows.find(std::string_view(name));
    return it==windows.end() ? WindowAppearance{} : it->second;
}
bool IsWindowOverlay(const char* name) { return WindowForModel(name).overlay; }
bool HasMeasuredWindowReplacement(const char* name) { return WindowForModel(name).measuredReplacement; }
WindowColor WindowTint(const char* name) { return WindowForModel(name).color; }
}

bool Re3PixelNativeFixture=false;
#if defined(RW_D3D9) || defined(RW_D3D11)
namespace gta2k::pixel {
unsigned FacadeSeed(const CVector& position)
{
    return BuildingSeed(position.x, position.y);
}

float NightFixtureIntensity(){
    struct Night { float morning,evening,fade; };
    static const Night night=[] {
        Night value{};
        for (const auto& row : ModData::Rows("world"))
            if (row.size()==4 && row[0]=="night" && ModData::Number(row[1],value.morning) &&
                ModData::Number(row[2],value.evening) && ModData::Number(row[3],value.fade) &&
                value.morning>=0 && value.morning<value.evening && value.evening<=24 && value.fade>0)
                return value;
        return Night{};
    }();
    if (night.fade<=0) return 0.f;
    const float hour=CClock::GetHours()+CClock::GetMinutes()/60.f;
    return std::clamp((std::max)(night.morning-hour,hour-night.evening)/night.fade,0.f,1.f);
}

struct PanelGroup {
    std::string name;
    float dx,y,dy,z,offset,range,red,green,blue,facing;
    int r,g,b,a;
    float radius,visibility;
    std::vector<CVector> panels;
};

static const std::map<int,PanelGroup>& PanelLights()
{
    static const auto groups=[] {
        std::map<int,PanelGroup> result;
        for (const auto& row : ModData::Rows("world")) {
            int id;
            if (row.size()!=19 || row[0]!="panels" || !ModData::Integer(row[1],id) || id<0) continue;
            PanelGroup g{};
            g.name=row[2];
            size_t i=3;
            bool valid=true;
            for (float* value : {&g.dx,&g.y,&g.dy,&g.z,&g.offset,&g.range,&g.red,&g.green,&g.blue,&g.facing})
                if (!ModData::Number(row[i++],*value)) valid=false;
            for (int* value : {&g.r,&g.g,&g.b,&g.a})
                if (!ModData::Integer(row[i++],*value) || *value<0 || *value>255) valid=false;
            if (valid && ModData::Number(row[17],g.radius) && ModData::Number(row[18],g.visibility) &&
                g.radius>0 && g.visibility>0 && g.range>0) result[id]=g;
        }
        for (const auto& row : ModData::Rows("world")) {
            int id;
            CVector v;
            if (row.size()!=5 || row[0]!="panel" || !ModData::Integer(row[1],id) || !result.count(id)) continue;
            if (ModData::Number(row[2],v.x) && ModData::Number(row[3],v.y) && ModData::Number(row[4],v.z))
                result[id].panels.push_back(v);
        }
        return result;
    }();
    return groups;
}

bool HasPanelLights(int model) { return PanelLights().count(model)!=0; }

void SubmitPanelLights(CEntity* entity,float night){
    const auto id=entity->GetModelIndex();
    const auto it=PanelLights().find(id);
    auto* model=CModelInfo::GetModelInfo(id);
    if (!model || it==PanelLights().end() || _stricmp(model->GetModelName(),it->second.name.c_str())) return;
    const auto& g=it->second;
    const auto& panels=g.panels;
    const auto& matrix=entity->GetMatrix();
    const auto corona=reinterpret_cast<std::uintptr_t>(entity);
    const auto& eye=TheCamera.GetPosition();
    for(unsigned i=0;i<std::size(panels);++i){
        const auto& panel=panels[i];
        // Aim at different areas of the existing pitch. Put each emitter
        // in front of its lens so the panel does not occlude its halo.
        const CVector target(g.dx*panel.x,g.y+g.dy*panel.y,g.z);
        CVector inward(target.x-panel.x,target.y-panel.y,0.f);
        inward.Normalise();
        const CVector position=matrix*(panel+inward*g.offset);
        const CVector front=Multiply3x3(matrix,inward);
        CVector axis=matrix*target-position;
        axis.Normalise();
        Re3PixelLight(CPointLights::LIGHT_DIRECTIONAL,position,axis,g.range,
            g.red*night,g.green*night,g.blue*night);

        const float distance=(eye-position).Magnitude();
        const float facing=DotProduct(eye-position,front)/(std::max)(distance,1.f);
        const float glow=night*std::clamp(g.facing*facing,0.f,1.f);
        if(glow>0.f)
            CCoronas::RegisterCorona(corona+i+1,uint8(g.r),uint8(g.g),uint8(g.b),uint8(g.a*glow),
                position,g.radius,g.visibility,CCoronas::TYPE_NORMAL,CCoronas::FLARE_NONE,
                CCoronas::REFLECTION_OFF,CCoronas::LOSCHECK_OFF,CCoronas::STREAK_OFF,0.f);
    }
}

}
CVector gta2k::pixel::FixtureLocalDirection(int model,int effect){
    struct Direction { int model,begin,end; CVector axis; };
    static const auto directions=[] {
        std::vector<Direction> result;
        for (const auto& row : ModData::Rows("world")) {
            Direction d{};
            if (row.size()==7 && row[0]=="fixture" && ModData::Integer(row[1],d.model) &&
                ModData::Integer(row[2],d.begin) && ModData::Integer(row[3],d.end) && d.begin>=0 && d.begin<d.end &&
                ModData::Number(row[4],d.axis.x) && ModData::Number(row[5],d.axis.y) && ModData::Number(row[6],d.axis.z))
                result.push_back(d);
        }
        return result;
    }();
    for (const auto& d : directions)
        if (d.model==model && effect>=d.begin && effect<d.end) return d.axis;
    return CVector(0,0,0);
}
void Re3PixelFixtureLight(CEntity* entity,int effect,const CVector& position,float radius,float red,float green,float blue){
    const auto local=gta2k::pixel::FixtureLocalDirection(entity->GetModelIndex(),effect);
    const bool spot=local.MagnitudeSqr()>0;
    CVector direction(0,0,0);
    if(spot){direction=entity->GetRight()*local.x+entity->GetForward()*local.y+entity->GetUp()*local.z;direction.Normalise();}
    const auto type=spot?CPointLights::LIGHT_DIRECTIONAL:CPointLights::LIGHT_POINT;
    Re3EffectsAlphaPointLight(type,radius,red,green,blue);
    Re3PixelLight(type,position,direction,radius,red,green,blue);
}
#else
void Re3PixelFixtureLight(CEntity*,int,const CVector&,float,float,float,float){}
#endif

#ifdef RW_D3D11
gta2k::pixel::WindowAppearance Re3PixelD3D11WindowAppearance(int id)
{
    if (id < 0 || id >= MODELINFOSIZE) return {};
    auto* model = CModelInfo::GetModelInfo(id);
    if (!model) return {};
    struct Entry {
        char name[MAX_MODEL_NAME + 1]{};
        gta2k::pixel::WindowAppearance appearance;
        bool valid = false;
    };
    static thread_local std::array<Entry, MODELINFOSIZE> models;
    auto& cached = models[id];
    const auto* name = model->GetModelName();
    // Model IDs can be reused when definitions are reloaded. Match the
    // current name before reusing its facade classification.
    if (!cached.valid || std::strncmp(cached.name, name, MAX_MODEL_NAME) != 0) {
        std::memcpy(cached.name, name, MAX_MODEL_NAME);
        cached.appearance = {gta2k::pixel::IsWindowOverlay(cached.name),
                             gta2k::pixel::WindowTint(cached.name),
                             gta2k::pixel::HasMeasuredWindowReplacement(cached.name)};
        cached.valid = true;
    }
    return cached.appearance;
}
#endif

bool Re3PixelIsWindowOverlay(CEntity* entity){
    if(!entity)return false;
#ifdef RW_D3D11
    return Re3PixelD3D11WindowAppearance(entity->GetModelIndex()).overlay;
#else
    auto* model=CModelInfo::GetModelInfo(entity->GetModelIndex());
    return model && gta2k::pixel::IsWindowOverlay(model->GetModelName());
#endif
}
CVector Re3PixelWindowTint(CEntity* entity){
    const auto color=gta2k::pixel::WindowTint(CModelInfo::GetModelInfo(entity->GetModelIndex())->GetModelName());
    return CVector(color.red,color.green,color.blue);
}

#if defined(RW_D3D9) || defined(RW_D3D11)
const AircraftLighting* Re3AircraftLighting(int model)
{
    static const auto aircraft=[] {
        std::map<int,AircraftLighting> result;
        for (const auto& row : ModData::Rows("world")) {
            int id;
            float radius;
            if (row.size()==5 && row[0]=="aircraft" && ModData::Integer(row[1],id) && id>=0 &&
                ModData::Number(row[4],radius) && radius>=0)
                result[id]={row[2]=="1",row[3]=="1",radius};
        }
        return result;
    }();
    const auto it=aircraft.find(model);
    return it==aircraft.end() ? nullptr : &it->second;
}

namespace {
struct AircraftLamps {
    float spar,tolerance,bottom,top,threshold;
    CVector tip,tail,beacon;
    float halo,smallMin,smallMax,largeMin,largeMax,visibility,smallRadius,largeRadius,front,side,aft;
    struct Light { int r,g,b; float scale; } lights[5];
    int cycle,firstEnd,secondStart,secondEnd,beaconStart,beaconEnd;
};

const AircraftLamps& NavigationLights()
{
    static const auto settings=[] {
        AircraftLamps v{};
        for (const auto& row : ModData::Rows("world")) {
            size_t i=1;
            if (row.size()==15 && row[0]=="wing") {
                for (auto* f : {&v.spar,&v.tolerance,&v.bottom,&v.top,&v.threshold,
                                &v.tip.x,&v.tip.y,&v.tip.z,&v.tail.x,&v.tail.y,&v.tail.z,
                                &v.beacon.x,&v.beacon.y,&v.beacon.z})
                    if (!ModData::Number(row[i++],*f)) return AircraftLamps{};
            }
            if (row.size()==12 && row[0]=="navigation") {
                for (auto* f : {&v.halo,&v.smallMin,&v.smallMax,&v.largeMin,&v.largeMax,&v.visibility,
                                &v.smallRadius,&v.largeRadius,&v.front,&v.side,&v.aft})
                    if (!ModData::Number(row[i++],*f)) return AircraftLamps{};
                if (v.smallMin>v.smallMax || v.largeMin>v.largeMax) return AircraftLamps{};
            }
            if (row.size()==6 && row[0]=="navigationLight") {
                int slot;
                if (!ModData::Integer(row[1],slot) || slot<0 || slot>=5) continue;
                auto& light=v.lights[slot];
                i=2;
                for (int* c : {&light.r,&light.g,&light.b})
                    if (!ModData::Integer(row[i++],*c) || *c<0 || *c>255) return AircraftLamps{};
                if (!ModData::Number(row[5],light.scale)) return AircraftLamps{};
            }
            if (row.size()==7 && row[0]=="navigationCycle")
                for (int* t : {&v.cycle,&v.firstEnd,&v.secondStart,&v.secondEnd,&v.beaconStart,&v.beaconEnd})
                    if (!ModData::Integer(row[i++],*t) || *t<0) return AircraftLamps{};
        }
        return v;
    }();
    return settings;
}
}

// Clipped wings may retain the original light dummies. Measure the actual
// span near the main spar when the active vehicle definition requests it.
CVector Re3PixelAircraftTip(CVehicle* vehicle){
    auto* model=static_cast<CVehicleModelInfo*>(CModelInfo::GetModelInfo(vehicle->GetModelIndex()));
    const auto tip=model->m_positions[PLANE_POS_LIGHT_RIGHT];
    const auto* rule=Re3AircraftLighting(vehicle->GetModelIndex());
    const auto& rig=NavigationLights();
    if(!rule || !rule->measureSpan || rig.threshold<=0)return tip;
    auto* object=vehicle->m_rwObject;
    if(!object || RwObjectGetType(object)!=rpCLUMP)return tip;
    struct Skin { CVehicle* vehicle; float span; const AircraftLamps& rig; } skin{vehicle,0,rig};
    RpClumpForAllAtomics(reinterpret_cast<RpClump*>(object),[](RpAtomic* atomic,void* context){
        auto& skin=*static_cast<Skin*>(context);
        auto* geometry=RpAtomicGetGeometry(atomic);
        if(!geometry || !geometry->numMorphTargets || !RpAtomicGetFlags(atomic))return atomic;
        auto* vertices=RpMorphTargetGetVertices(RpGeometryGetMorphTarget(geometry,0));
        if(!vertices)return atomic;
        const CMatrix local=Invert(skin.vehicle->GetMatrix())*CMatrix(RwFrameGetLTM(RpAtomicGetFrame(atomic)));
        for(int i=0;i<RpGeometryGetNumVertices(geometry);i++){
            const CVector v=local*CVector(vertices[i]);
            if(std::abs(v.y-skin.rig.spar)<skin.rig.tolerance && v.z>skin.rig.bottom && v.z<skin.rig.top)
                skin.span=std::max(skin.span,std::abs(v.x));
        }
        return atomic;
    },&skin);
    if(skin.span<=0.f)return tip;
    if(skin.span<rig.threshold)return CVector(std::min(rig.tip.x,skin.span),rig.tip.y,rig.tip.z);
    return CVector(skin.span,tip.y,tip.z);
}
void Re3PixelAircraftLights(CVehicle* vehicle){
    if(!vehicle)return;
    const auto& rig=NavigationLights();
    if(!Re3AircraftLighting(vehicle->GetModelIndex()) || rig.cycle<=0 || rig.visibility<=0 || rig.threshold<=0)return;
    const auto right=Re3PixelAircraftTip(vehicle);
    const bool wingless=std::abs(right.x)<rig.threshold;
    auto* model=static_cast<CVehicleModelInfo*>(CModelInfo::GetModelInfo(vehicle->GetModelIndex()));
    const CVector tail=wingless?rig.tail:model->m_positions[PLANE_POS_LIGHT_TAIL];
    const auto& matrix=vehicle->GetMatrix();
    const CVector port=matrix*CVector(-right.x,right.y,right.z),starboard=matrix*right,aft=matrix*tail;
    const auto view=TheCamera.GetPosition()-vehicle->GetPosition();
    const float distance=view.Magnitude(),forward=DotProduct(view,vehicle->GetForward()),side=DotProduct(view,vehicle->GetRight());
    // A bounded optical halo remains legible from street level. The emitting
    // position and surface-light radius stay fixed as the camera moves.
    const float halo=std::clamp(distance*rig.halo,wingless?rig.smallMin:rig.largeMin,wingless?rig.smallMax:rig.largeMax);
    auto lamp=[&](unsigned slot,const CVector& position,unsigned index,bool on,bool visible=true){
        const auto& light=rig.lights[index];
        if(light.scale<=0)return;
        CCoronas::RegisterCorona((uintptr)vehicle+slot,on&&visible?light.r:0,on&&visible?light.g:0,on&&visible?light.b:0,255,
            position,halo*light.scale,rig.visibility,CCoronas::TYPE_NORMAL,CCoronas::FLARE_NONE,
            CCoronas::REFLECTION_OFF,CCoronas::LOSCHECK_OFF,CCoronas::STREAK_OFF,0.f);
        if(on)Re3PixelLight(CPointLights::LIGHT_POINT,position,CVector(0,0,0),wingless?rig.smallRadius:rig.largeRadius,
                            light.r/255.f,light.g/255.f,light.b/255.f);
    };
    lamp(10,port,0,true,forward>rig.front*distance && side<rig.side*distance);
    lamp(11,starboard,1,true,forward>rig.front*distance && side>-rig.side*distance);
    lamp(12,aft,2,true,forward<rig.aft*distance);
    const int tick=int(CTimer::GetTimeInMilliseconds()%rig.cycle);
    const bool flash=tick<rig.firstEnd || (tick>=rig.secondStart && tick<rig.secondEnd);
    lamp(13,port,3,!wingless && flash);
    lamp(14,starboard,3,!wingless && flash);
    const auto beacon=wingless?matrix*rig.beacon:aft;
    lamp(15,beacon,4,tick>=rig.beaconStart && tick<rig.beaconEnd);
}

void Re3PixelSolarDirection(CVector& direction){
    if(!gta2k::pixel::UsesAuthoredSun())return;
    static const float degrees=[] {
        float value;
        for (const auto& row : ModData::Rows("world"))
            if (row.size()==2 && row[0]=="latitude" && ModData::Number(row[1],value) && std::abs(value)<=90.f)
                return value;
        return std::numeric_limits<float>::quiet_NaN();
    }();
    if (!std::isfinite(degrees)) return;
    const float hour=CClock::GetHours()+CClock::GetMinutes()/60.f+CClock::GetSeconds()/3600.f;
    const float angle=(hour-12.f)*(PI/12.f),latitude=degrees*(PI/180.f);
    direction=CVector(-Sin(angle),-Sin(latitude)*Cos(angle),Cos(latitude)*Cos(angle));
}
namespace {
enum class SkyTexture : unsigned { Halo, Moon, SolarDisc };

struct CelestialField {
    CVector sun, eye;
    float clear, height;

    struct Star { CVector axis; float size, light; };
    static const std::array<Star, 640>& Stars()
    {
        static const auto stars = [] {
            std::array<Star, 640> values;
            for (unsigned i = 0; i < values.size(); ++i) {
                const float z = (i+.5f)/640.f, angle = i*2.39996323f;
                const float radius = std::sqrt(1-z*z);
                const unsigned hash = i*1664525u + 1013904223u;
                const float magnitude = float((hash>>16)&255)/255.f;
                values[i] = {{radius*Cos(angle), radius*Sin(angle), z}, .45f+.35f*magnitude,
                             30.f+100.f*std::pow(magnitude,5.f)};
            }
            return values;
        }();
        return stars;
    }

    template<class Project, class Sprite, class Disc>
    void Visit(Project project, Sprite sprite, Disc disc) const
    {
        const float night = std::clamp((-sun.z-.04f)*5.f,0.f,1.f)*clear;
        RwV3d p;
        float sx,sy;
        if (night > 0.f) {
            for (const auto& star : Stars()) {
                if (!project(eye + star.axis*150.f, p, sx, sy)) continue;
                const float intensity = night*star.light*std::clamp(star.axis.z*5.f,0.f,1.f);
                const float size = star.size*height/720.f;
                sprite(SkyTexture::Halo,p,size,size,intensity*.92f,intensity*.96f,intensity);
            }
        }
        if (clear <= 0.f || sun.z == 0.f) return;
        const bool moon = sun.z < 0.f;
        const auto axis = moon ? sun*-1.f : sun;
        if (!project(eye + axis*150.f, p, sx, sy)) return;
        const float visibility = clear*std::clamp(axis.z*20.f,0.f,1.f);
        const float radius = moon ? 1.f : .8f;
        sprite(SkyTexture::Halo,p,sx*radius*4,sy*radius*4,visibility*(moon?8:45),
               visibility*(moon?10:33),visibility*(moon?14:20));
        if (moon) sprite(SkyTexture::Moon,p,sx*radius,sy*radius,visibility*205,visibility*215,visibility*232);
        else disc(p,sx*radius,sy*radius,visibility,std::clamp((.25f-axis.z)*4.f,0.f,1.f));
    }
};

RwRaster* SkyRaster(SkyTexture texture)
{
    return texture == SkyTexture::SolarDisc ? nullptr :
        RwTextureGetRaster(gpCoronaTexture[texture == SkyTexture::Moon ? 2 : 0]);
}

bool ProjectCelestial(const CVector& world, RwV3d& screen, float& sx, float& sy)
{
    return CSprite::CalcScreenCoors(world,&screen,&sx,&sy,false);
}

template<class Vertex>
void SolarDisc(const RwV3d& p, float width, float height, Vertex set)
{
    for (int i = 0; i < 66; ++i) {
        const float angle = (i-1)*2.f*PI/64.f;
        set(i, p.x+(i ? width*Cos(angle) : 0.f), p.y+(i ? height*Sin(angle) : 0.f));
    }
}

void DrawNativeCelestial(const CelestialField& field)
{
    auto bound = SkyTexture::Halo;
    field.Visit(ProjectCelestial,[&](SkyTexture texture,const RwV3d& p,float x,float y,int r,int g,int b) {
        if (texture != bound) {
            RwRenderStateSet(rwRENDERSTATETEXTURERASTER,SkyRaster(texture));
            bound = texture;
        }
        CSprite::RenderOneXLUSprite(p.x,p.y,p.z,x,y,uint8(r),uint8(g),uint8(b),255,1.f/p.z,255);
    },[](const RwV3d& p,float w,float h,float visibility,float warm) {
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER,nullptr);
        RwIm2DVertex vertices[66];
        SolarDisc(p,w,h,[&](int i,float x,float y) {
            auto* v=&vertices[i];
            RwIm2DVertexSetScreenX(v,x);RwIm2DVertexSetScreenY(v,y);
            RwIm2DVertexSetScreenZ(v,RwIm2DGetFarScreenZ());RwIm2DVertexSetCameraZ(v,p.z);
            RwIm2DVertexSetRecipCameraZ(v,1.f/p.z);
            RwIm2DVertexSetIntRGBA(v,255*visibility,(252-52*warm)*visibility,(235-115*warm)*visibility,255);
            RwIm2DVertexSetU(v,0,1.f/p.z);RwIm2DVertexSetV(v,0,1.f/p.z);
        });
        RwIm2DRenderPrimitive(rwPRIMTYPETRIFAN,vertices,66);
    });
}
}

#ifdef RW_D3D11
#include "../renderer/D3D11SpriteBuilder.h"
namespace {
struct CelestialScene final : rw::scene::SpriteScene {
    CelestialField field;
    SpriteCamera camera;
    explicit CelestialScene(const CelestialField& input) : field(input) {}
    void Record(const Draw& draw) const override
    {
        ImmediateSpriteQuads batch(camera, draw);
        field.Visit([&](const CVector& world, RwV3d& p, float& x, float& y) {
            return batch.CalcScreenCoors(world,&p,&x,&y,false);
        }, [&](SkyTexture texture, const RwV3d& p, float x, float y, int r, int g, int b) {
            batch.texture = unsigned(texture);
            batch.RenderOneXLUSprite(p.x,p.y,p.z,x,y,uint8(r),uint8(g),uint8(b),255,1.f/p.z,255);
        }, [&](const RwV3d& p, float w, float h, float visibility, float warm) {
            batch.Finish();
            batch.groups.clear();
            std::array<rw::scene::SpriteVertex,66> fan;
            const uint32 color = 0xff000000u | (uint32(255*visibility)<<16) |
                (uint32((252-52*warm)*visibility)<<8) | uint32((235-115*warm)*visibility);
            SolarDisc(p,w,h,[&](int i, float x, float y) {
                fan[i] = {x,y,camera.farZ,1.f/(1.f/p.z),color,0,0};
            });
            std::array<rw::scene::SpriteVertex,64*3> triangles;
            for (unsigned i=0; i<64; ++i) {
                triangles[i*3] = fan[0];
                triangles[i*3+1] = fan[i+1];
                triangles[i*3+2] = fan[i+2];
            }
            draw(triangles.data(),unsigned(triangles.size()),unsigned(SkyTexture::SolarDisc),SpriteBlend::Add,false);
        });
        batch.Finish();
    }
};
}
#endif

void Re3PixelRenderSkyBodies()
{
    if (!Re3PixelSkyBodies()) return;
    const CelestialField field{CTimeCycle::GetSunDirection(),TheCamera.GetPosition(),
        1.f-std::clamp(Max(CWeather::Foggyness,CWeather::CloudCoverage),0.f,1.f),float(SCREEN_HEIGHT)};
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER,SkyRaster(SkyTexture::Halo));
#ifdef RW_D3D11
    if (rw::d3d11::CanSubmitScreenSprites()) {
        const std::vector<rw::scene::SpriteTextureRef> textures{
            rw::d3d11::CaptureSpriteTexture(SkyRaster(SkyTexture::Halo)),
            rw::d3d11::CaptureSpriteTexture(SkyRaster(SkyTexture::Moon)), nullptr};
        auto scene = std::make_shared<CelestialScene>(field);
        if (rw::d3d11::SubmitScreenSprites(std::move(scene),textures,SpriteBlend::Add)) {
            // Native consumers inherit the last bound texture, including when the body is offscreen.
            RwV3d p;
            float sx,sy;
            const bool moon = field.sun.z < 0.f;
            const auto axis = moon ? field.sun*-1.f : field.sun;
            if (field.clear > 0.f && axis.z > 0.f && ProjectCelestial(field.eye + axis*150.f,p,sx,sy))
                RwRenderStateSet(rwRENDERSTATETEXTURERASTER,SkyRaster(moon ? SkyTexture::Moon : SkyTexture::SolarDisc));
            return;
        }
    }
#endif
    DrawNativeCelestial(field);
}
#else
void Re3PixelAircraftLights(CVehicle*){}
void Re3PixelRenderSkyBodies(){}
void Re3PixelSolarDirection(CVector&){}
#endif
