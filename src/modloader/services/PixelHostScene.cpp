#include "common.h"
#include "PixelHost.h"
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

bool Re3PixelNativeFixture=false;
#if defined(RW_D3D9) || defined(RW_D3D11)
namespace gta2k::pixel {
unsigned FacadeSeed(const CVector& position)
{
    return BuildingSeed(position.x, position.y);
}

float NightFixtureIntensity(){
    const float hour=CClock::GetHours()+CClock::GetMinutes()/60.f;
    return std::clamp((hour<12?6.5f-hour:hour-18.f)*2.f,0.f,1.f);
}

void SubmitStadiumFloodlights(CEntity* entity,float night){
    SubmitStadiumFloodlights(entity->GetMatrix(), reinterpret_cast<std::uintptr_t>(entity), night);
}

void SubmitStadiumFloodlights(const CMatrix& matrix,std::uintptr_t corona,float night){
    // Centers of the inward-facing Floodlight quads in clnm_stadium.dff.
    static const CVector panels[]={
        {102.562f,7.072f,25.365f}, {96.744f,-56.369f,25.365f},
        {74.384f,132.311f,25.365f}, {101.042f,74.930f,25.365f},
        {-.705f,163.667f,25.365f}, {-97.113f,-56.062f,25.365f},
        {-102.630f,6.474f,25.365f}, {-101.762f,74.895f,25.365f},
        {-74.906f,131.392f,25.365f}
    };
    const auto& eye=TheCamera.GetPosition();
    for(unsigned i=0;i<std::size(panels);++i){
        const auto& panel=panels[i];
        // Aim at different areas of the existing pitch. Put each emitter
        // in front of its lens so the panel does not occlude its halo.
        const CVector target(.16f*panel.x,10.f+.27f*panel.y,-29.f);
        CVector inward(target.x-panel.x,target.y-panel.y,0.f);
        inward.Normalise();
        const CVector position=matrix*(panel+inward*.32f);
        const CVector front=Multiply3x3(matrix,inward);
        CVector axis=matrix*target-position;
        axis.Normalise();
        Re3PixelLight(CPointLights::LIGHT_DIRECTIONAL,position,axis,168.f,
            1.85f*night,1.72f*night,1.53f*night);

        const float distance=(eye-position).Magnitude();
        const float facing=DotProduct(eye-position,front)/(std::max)(distance,1.f);
        const float glow=night*std::clamp(4.f*facing,0.f,1.f);
        if(glow>0.f)
            CCoronas::RegisterCorona(corona+i+1,255,240,219,uint8(105.f*glow),
                position,7.f,700.f,CCoronas::TYPE_NORMAL,CCoronas::FLARE_NONE,
                CCoronas::REFLECTION_OFF,CCoronas::LOSCHECK_OFF,CCoronas::STREAK_OFF,0.f);
    }
}

}
CVector gta2k::pixel::FixtureLocalDirection(int model,int effect){
    // Aim at the receiving panel, not the tip of its old decorative cone. The
    // authored effect ordinal is local to its contiguous native model group.
    // Other fixtures retain their native point-light distribution.
    CVector local(0,0,0);
    if(model==1631 && effect>=24 && effect<27)
        local=CVector(.58f,1.16f,-.40f);
    if(model==1720 && effect>=51 && effect<69){
        if(effect<54)local=CVector(-.884f,-1.393f,10.613f);
        else if(effect<63)local=CVector(.885f,1.395f,10.614f);
        else local=CVector(-1.642f,.17f,10.614f);
    }
    return local;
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
// A Dodo can be shipped with clipped or full wings. Lamp dummies survive
// the clipped mesh. Measure the lateral extent near the main spar instead.
CVector Re3PixelAircraftTip(CVehicle* vehicle){
    auto* model=static_cast<CVehicleModelInfo*>(CModelInfo::GetModelInfo(vehicle->GetModelIndex()));
    const auto tip=model->m_positions[PLANE_POS_LIGHT_RIGHT];
    if(vehicle->GetModelIndex()!=MI_DODO && vehicle->GetModelIndex()!=MI_DEADDODO)return tip;
    auto* object=vehicle->m_rwObject;
    if(!object || RwObjectGetType(object)!=rpCLUMP)return tip;
    struct Skin { CVehicle* vehicle; float span; } skin{vehicle,0};
    RpClumpForAllAtomics(reinterpret_cast<RpClump*>(object),[](RpAtomic* atomic,void* context){
        auto& skin=*static_cast<Skin*>(context);
        auto* geometry=RpAtomicGetGeometry(atomic);
        if(!geometry || !geometry->numMorphTargets || !RpAtomicGetFlags(atomic))return atomic;
        auto* vertices=RpMorphTargetGetVertices(RpGeometryGetMorphTarget(geometry,0));
        if(!vertices)return atomic;
        const CMatrix local=Invert(skin.vehicle->GetMatrix())*CMatrix(RwFrameGetLTM(RpAtomicGetFrame(atomic)));
        for(int i=0;i<RpGeometryGetNumVertices(geometry);i++){
            const CVector v=local*CVector(vertices[i]);
            if(std::abs(v.y+.48f)<2.f && v.z>0.f && v.z<2.5f)
                skin.span=std::max(skin.span,std::abs(v.x));
        }
        return atomic;
    },&skin);
    if(skin.span<=0.f)return tip;
    if(skin.span<2.f)return CVector(std::min(.79f,skin.span),-.48f,1.04f);
    return CVector(skin.span,tip.y,tip.z);
}
void Re3PixelAircraftLights(CVehicle* vehicle){
    if(!vehicle)return;
    const auto right=Re3PixelAircraftTip(vehicle);
    const bool wingless=std::abs(right.x)<2.f;
    auto* model=static_cast<CVehicleModelInfo*>(CModelInfo::GetModelInfo(vehicle->GetModelIndex()));
    const CVector tail=wingless?CVector(.003f,-6.64f,1.85f):model->m_positions[PLANE_POS_LIGHT_TAIL];
    const auto& matrix=vehicle->GetMatrix();
    const CVector port=matrix*CVector(-right.x,right.y,right.z),starboard=matrix*right,aft=matrix*tail;
    const auto view=TheCamera.GetPosition()-vehicle->GetPosition();
    const float distance=view.Magnitude(),forward=DotProduct(view,vehicle->GetForward()),side=DotProduct(view,vehicle->GetRight());
    // A bounded optical halo remains legible from street level. The emitting
    // position and surface-light radius stay fixed as the camera moves.
    const float halo=std::clamp(distance*.003f,wingless?.75f:1.6f,wingless?3.f:6.f);
    auto lamp=[&](unsigned slot,const CVector& position,int r,int g,int b,float scale,bool on,bool visible=true){
        CCoronas::RegisterCorona((uintptr)vehicle+slot,on&&visible?r:0,on&&visible?g:0,on&&visible?b:0,255,
            position,halo*scale,3500.f,CCoronas::TYPE_NORMAL,CCoronas::FLARE_NONE,
            CCoronas::REFLECTION_OFF,CCoronas::LOSCHECK_OFF,CCoronas::STREAK_OFF,0.f);
        if(on)Re3PixelLight(CPointLights::LIGHT_POINT,position,CVector(0,0,0),wingless?4.f:12.f,r/255.f,g/255.f,b/255.f);
    };
    lamp(10,port,255,24,12,1,true,forward>-.4f*distance && side<.3f*distance);
    lamp(11,starboard,24,255,48,1,true,forward>-.4f*distance && side>-.3f*distance);
    lamp(12,aft,220,230,255,1,true,forward<.1f*distance);
    const auto tick=CTimer::GetTimeInMilliseconds()%1200;
    const bool flash=tick<90 || (tick>=180 && tick<270);
    lamp(13,port,240,245,255,1.65f,!wingless && flash);
    lamp(14,starboard,240,245,255,1.65f,!wingless && flash);
    // A fuselage beacon on the wingless variant; an aft beacon on the airliner.
    const auto beacon=wingless?matrix*CVector(0,-.48f,1.09f):aft;
    lamp(15,beacon,255,20,8,1.3f,tick>=600 && tick<800);
}

void Re3PixelSolarDirection(CVector& direction){
    if(!gta2k::pixel::UsesAuthoredSun())return;
    // Fixed equinox at Liberty City's New York reference latitude. One shared
    // hour angle drives the disc, forward lighting and shadow/material passes.
    // This is a repeatable game-day model, not a calendar lunar ephemeris.
    const float hour=CClock::GetHours()+CClock::GetMinutes()/60.f+CClock::GetSeconds()/3600.f;
    const float angle=(hour-12.f)*(PI/12.f),latitude=40.7f*(PI/180.f);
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
