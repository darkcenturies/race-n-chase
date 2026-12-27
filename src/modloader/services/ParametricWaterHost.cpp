#if defined(RW_D3D9) || defined(RW_D3D11)
#define WITHWINDOWS
#define NOMINMAX
#define WITHD3D
#endif
#include "common.h"
#include "ParametricWaterHost.h"
#ifdef RW_D3D9
#include "PixelStorm.h"
#include "Pools.h"
#endif

#if defined(RW_D3D9) || defined(RW_D3D11)
#include "Camera.h"
#include "Clock.h"
#include "Coronas.h"
#include "Timecycle.h"
#include "Weather.h"
#include "WaterLevel.h"
#include "main.h"
#include "PipelineHost.h"
#include "PixelHost.h"
#include "World.h"
#include "ColPoint.h"
#include "Entity.h"
#include "Timer.h"
#include "../../vendor/librw/src/WaterWaveSpectrum.h"
#ifdef RW_D3D9
#include "ParametricWaterShaders.h"
#else
#include "ModelInfo.h"
#include "PixelWorldProjection.h"
#include "Pools.h"
#include "Treadable.h"
#include "D3D11SceneMembership.h"
#include "../../vendor/librw/src/d3d/Gta2kD3D11RecordingContext.h"
#include "../../vendor/librw/src/d3d/rwd3dimpl.h"
#include "../../vendor/librw/src/d3d/Gta2kD3D11Water.h"
#include "../../vendor/librw/src/d3d/Gta2kD3D11OpaqueMesh.h"
#include "../../vendor/librw/src/RenderImmediate.h"
#include <wrl/client.h>
#endif
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <filesystem>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#ifdef RW_D3D9
// WaterLevel and Particle own the active particle dictionary references.
// Never store their rasters across a reload or release them on water reset.
extern RwTexture *gpWaterTex, *gpWakeOldTex;
namespace rw::d3d {
extern void* parametricWaterVS;
extern void* parametricWaterPS;
}
#endif

namespace {
constexpr int FieldSize = 64;
using gta2k::water::Tau;
using gta2k::water::UnitNoise;
using Float4 = std::array<float,4>;
#ifdef RW_D3D9
using WaterDevice = IDirect3DDevice9;
using WaterTexture = IDirect3DTexture9;
constexpr std::array<D3DSAMPLERSTATETYPE,7> SamplerStates = {
    D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV, D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER,
    D3DSAMP_SRGBTEXTURE, D3DSAMP_MAXANISOTROPY
};
constexpr std::array<DWORD,7> WaterSampler = {
    D3DTADDRESS_WRAP, D3DTADDRESS_WRAP, D3DTEXF_LINEAR, D3DTEXF_LINEAR, D3DTEXF_LINEAR, FALSE, 1
};
constexpr std::array<DWORD,7> SceneSampler = {
    D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP, D3DTEXF_LINEAR, D3DTEXF_LINEAR, D3DTEXF_NONE, FALSE, 1
};
struct SurfaceResources {
    IDirect3DVertexShader9* vertex = nullptr;
    IDirect3DPixelShader9* pixel = nullptr;
    IDirect3DVertexShader9* planarVertex = nullptr;
    IDirect3DPixelShader9* planarPixel = nullptr;
    std::array<IDirect3DTexture9*,3> fields{};
    IDirect3DTexture9* windField = nullptr;
    IDirect3DTexture9* shoreDistance = nullptr;
    RwRaster* opaqueScene = nullptr;
    RwRaster* skyScene = nullptr;
    RwCamera* reflectionCamera = nullptr;
    RwCamera* vehicleCamera = nullptr;
    RwCamera* planarCamera = nullptr;
    D3DFORMAT sceneFormat = D3DFMT_UNKNOWN;
    D3DFORMAT skyFormat = D3DFMT_UNKNOWN;
    DWORD normalAnisotropy = 1;
    bool attempted = false;
    bool planarAttempted = false;
} resources;
struct SavedSampler {
    IDirect3DBaseTexture9* texture = nullptr;
    std::array<DWORD,SamplerStates.size()> settings{};
};
std::array<SavedSampler,11> saved;
Float4 reflectionProbe{};
uint32 reflectionStamp = 0;
bool reflectionVisible = false;
#else
using Microsoft::WRL::ComPtr;
using WaterDevice = ID3D11Device;
using WaterTexture = ID3D11ShaderResourceView;

struct FrameCopy {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<WaterTexture> view;
    unsigned width = 0, height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    DXGI_SAMPLE_DESC samples{};
};
struct SurfaceResources {
    WaterTexture* fields[3]{};
    WaterTexture* windField = nullptr;
    WaterTexture* shoreFoam = nullptr;
    WaterTexture* shoreDistance = nullptr;
    WaterTexture* bedDetail = nullptr;
    FrameCopy opaqueScene, skyScene, opaqueDepth;
    RwCamera* planarCamera = nullptr;
    RwMatrix planarPose;
    RwV2d planarWindow, planarOffset;
    rw::RawMatrix planarProjection;
    bool attempted = false, ready = false;
    unsigned normalAnisotropy = 4;
} resources;
#endif
bool planarVisible = false;
bool planarCached = false;
uint32 planarStamp = 0;
float planarLevel = 0.f;
float planarNight = 0.f;
constexpr float PlanarRange = 720.f;
float activeFlatOffset = 0;
bool skyVisible = false;
constexpr unsigned ShoreMapSize = 512;
constexpr float ShoreMapSpan = 384.f;
constexpr float ShoreReach = 7.5f;
constexpr float ContactReach = 1.5f;
constexpr float MinShoreContourSpan = 4.f;
constexpr float ShoreBedRange = 5.8f;
Float4 shoreMap{};
uint32 shoreMapStamp = 0;

struct ShoreRaster {
    struct Segment { CVector a, b; };

    float originX, originY, level;
    std::vector<uint8> pixels = std::vector<uint8>(ShoreMapSize*ShoreMapSize);
    std::vector<uint8> bed = std::vector<uint8>(ShoreMapSize*ShoreMapSize);
    std::vector<uint8> contact = std::vector<uint8>(ShoreMapSize*ShoreMapSize);
    std::vector<Segment> segments;

    void AddSegment(const Segment& segment, float reach, std::vector<uint8>& mask) {
        const auto& [a, b]=segment;
        constexpr float step=ShoreMapSpan/ShoreMapSize;
        const auto column=[&](float x){return int(std::floor((x-originX)/step));};
        const auto row=[&](float y){return int(std::floor((y-originY)/step));};
        const int left=std::max(0,column(std::min(a.x,b.x)-reach));
        const int right=std::min(int(ShoreMapSize)-1,column(std::max(a.x,b.x)+reach));
        const int bottom=std::max(0,row(std::min(a.y,b.y)-reach));
        const int top=std::min(int(ShoreMapSize)-1,row(std::max(a.y,b.y)+reach));
        const float dx=b.x-a.x, dy=b.y-a.y;
        const float lengthSq=dx*dx+dy*dy;
        if(lengthSq<.0001f) return;
        for(int y=bottom;y<=top;++y)for(int x=left;x<=right;++x) {
            const float px=originX+(x+.5f)*step-a.x, py=originY+(y+.5f)*step-a.y;
            const float t=std::clamp((px*dx+py*dy)/lengthSq,0.f,1.f);
            const float ex=px-dx*t, ey=py-dy*t;
            const float distanceSq=ex*ex+ey*ey;
            if(distanceSq>=reach*reach) continue;
            const auto strength=uint8(255.f*(1.f-std::sqrt(distanceSq)/reach));
            auto& value=mask[y*ShoreMapSize+x];
            value=std::max(value,strength);
        }
    }

    void AddTriangle(const std::array<CVector,3>& vertices) {
        AddBed(vertices);
        std::array<CVector,2> ends{};
        unsigned crossings=0;
        for(unsigned i=0;i<vertices.size();++i) {
            const auto& a=vertices[i];
            const auto& b=vertices[(i+1)%vertices.size()];
            if((a.z<level)==(b.z<level)) continue;
            ends[crossings++]=a+(b-a)*((level-a.z)/(b.z-a.z));
        }
        if(crossings==2) segments.push_back({ends[0],ends[1]});
    }

    void RasterizeContours() {
        // A pier can be one collision model with many disconnected pilings.
        // Classify each connected waterline using its own world-space span.
        std::vector<size_t> parents(segments.size());
        std::unordered_map<std::uint64_t,size_t> endpoints;
        const auto root=[&](size_t i) {
            while(parents[i]!=i) {
                parents[i]=parents[parents[i]];
                i=parents[i];
            }
            return i;
        };
        const auto endpointKey=[](const CVector& p) {
            const auto x=std::uint32_t(std::lround(p.x*20.f));
            const auto y=std::uint32_t(std::lround(p.y*20.f));
            return (std::uint64_t(x)<<32)|y;
        };
        for(size_t i=0;i<segments.size();++i) {
            parents[i]=i;
            for(const auto& p:{segments[i].a,segments[i].b}) {
                const auto [at,inserted]=endpoints.try_emplace(endpointKey(p),i);
                if(!inserted) parents[root(i)]=root(at->second);
            }
        }
        struct Extents { float left, right, bottom, top; };
        constexpr float infinity=std::numeric_limits<float>::infinity();
        std::vector<Extents> bounds(segments.size(),{infinity,-infinity,infinity,-infinity});
        for(size_t i=0;i<segments.size();++i) {
            auto& box=bounds[root(i)];
            for(const auto& p:{segments[i].a,segments[i].b}) {
                box.left=std::min(box.left,p.x);
                box.right=std::max(box.right,p.x);
                box.bottom=std::min(box.bottom,p.y);
                box.top=std::max(box.top,p.y);
            }
        }
        for(size_t i=0;i<segments.size();++i) {
            const auto& box=bounds[root(i)];
            const bool coast=std::max(box.right-box.left,box.top-box.bottom)>=MinShoreContourSpan;
            AddSegment(segments[i],coast?ShoreReach:ContactReach,coast?pixels:contact);
        }
    }

    void AddBed(const std::array<CVector,3>& vertices) {
        const auto& a=vertices[0];
        const auto b=vertices[1]-a, c=vertices[2]-a;
        const float area=b.x*c.y-b.y*c.x;
        if(std::abs(area)<.001f ||
           std::min({a.z,vertices[1].z,vertices[2].z})>level+ShoreBedRange ||
           std::max({a.z,vertices[1].z,vertices[2].z})<level-ShoreBedRange) return;
        const float inverseArea=1.f/area;
        const float heightX=(b.z*c.y-b.y*c.z)*inverseArea;
        const float heightY=(b.x*c.z-b.z*c.x)*inverseArea;
        const float gradeSquared=heightX*heightX+heightY*heightY;
        // Level platforms and steep cliffs use the distance-to-shore band.
        if(gradeSquared<.0025f || gradeSquared>2.25f) return;
        constexpr float step=ShoreMapSpan/ShoreMapSize;
        const auto bounds=[&](float u,float v,float w,float origin) {
            const int low=int(std::ceil((std::min({u,v,w})-origin)/step-.5f));
            const int high=int(std::floor((std::max({u,v,w})-origin)/step-.5f));
            return std::array<int,2>{std::max(0,low),std::min(int(ShoreMapSize)-1,high)};
        };
        const auto columns=bounds(a.x,vertices[1].x,vertices[2].x,originX);
        const auto rows=bounds(a.y,vertices[1].y,vertices[2].y,originY);
        for(int y=rows[0];y<=rows[1];++y)for(int x=columns[0];x<=columns[1];++x) {
            const float px=originX+(x+.5f)*step-a.x, py=originY+(y+.5f)*step-a.y;
            const float v=(px*c.y-py*c.x)*inverseArea, w=(b.x*py-b.y*px)*inverseArea;
            if(v<0.f || w<0.f || v+w>1.f) continue;
            const float z=a.z+px*heightX+py*heightY-level;
            if(std::abs(z)>ShoreBedRange) continue;
            const auto encoded=uint8(std::lround(1.f+(z/ShoreBedRange*.5f+.5f)*254.f));
            auto& pixel=bed[y*ShoreMapSize+x];
            pixel=std::max(pixel,encoded);
        }
    }

};

template<class Emit>
void VisitShoreTriangles(CEntity& entity, float originX, float originY, float level, Emit emit) {
    const auto* model=entity.GetColModel();
    if(!model || model->boundingSphere.radius<=0.f) return;
    const auto& matrix=entity.GetMatrix();
    const auto centre=matrix*model->boundingSphere.center;
    const float reach=model->boundingSphere.radius+ShoreReach;
    if(std::abs(centre.z-level)>reach || centre.x+reach<originX || centre.y+reach<originY ||
       centre.x-reach>originX+ShoreMapSpan || centre.y-reach>originY+ShoreMapSpan) return;
    for(int i=0;model->vertices && model->triangles && i<model->numTriangles;++i) {
        const auto& triangle=model->triangles[i];
        if(triangle.surface==SURFACE_WATER) continue;
        emit({matrix*model->vertices[triangle.a].Get(),
                     matrix*model->vertices[triangle.b].Get(),
                     matrix*model->vertices[triangle.c].Get()});
    }
    constexpr std::array<std::array<unsigned,3>,8> walls{{
        {0,1,5},{0,5,4},{1,3,7},{1,7,5},{3,2,6},{3,6,7},{2,0,4},{2,4,6}
    }};
    for(int i=0;model->boxes && i<model->numBoxes;++i) {
        const auto& box=model->boxes[i];
        if(box.surface==SURFACE_WATER) continue;
        std::array<CVector,8> corners{};
        for(unsigned j=0;j<corners.size();++j)
            corners[j]=matrix*CVector(j&1?box.max.x:box.min.x,j&2?box.max.y:box.min.y,j&4?box.max.z:box.min.z);
        for(const auto& face:walls) emit({corners[face[0]],corners[face[1]],corners[face[2]]});
    }
}

struct WaterProfile {
    float swellHeight, swellFrequency, crestCompression, rippleScale, broadRipple, fineRipple;
};
constexpr std::array<WaterProfile,3> Profiles{{
    {.48f,1.09f,.34f,1.65f,.31f,.035f}, // Sheltered
    {1.f,.95f,.73f,1.43f,.36f,.068f},   // Harbour
    {1.32f,.85f,.84f,1.28f,.41f,.088f}  // Open Water
}};

constexpr float CalmWaveRadius=46.f;
constexpr float StormWaveRadius=70.f;
// A flat 32-metre sector may extend 22.63 metres inside its selection radius.
constexpr float WaveTileMargin=24.f;
float activeWaveRadius=CalmWaveRadius;
constexpr float BedSampleFadeStart=45.f;
constexpr float BedSampleFadeEnd=57.f;
constexpr int WaterTileSize = 32;
constexpr int GridStep = 2;
constexpr int GridCells = WaterTileSize/GridStep;
constexpr int GridSide = GridCells+1;
constexpr int NativeGridSide = 9;
struct WaterSettings {
    int mode = -1;
    unsigned profile = 2;
    Float4 slopeWeights{1.39f,.46f,1.17f,0.f};
    Float4 highlightWeights{.78f,.59f,1.94f,0.f};
    float middlePersistence = .48f;
    float finePersistence = .49f;
};

const WaterSettings& Settings() {
    static const WaterSettings settings = [] {
        wchar_t path[32768];
        const DWORD count = GetModuleFileNameW(nullptr,path,32768);
        if(!count || count>=32768) return WaterSettings{};
        const auto ini = std::filesystem::path(path).parent_path() / L"gta-2k.ini";
        const int mode = int(GetPrivateProfileIntW(L"Experimental",L"ParametricWater",-1,ini.c_str()));
        const unsigned profile = GetPrivateProfileIntW(L"Experimental",L"ParametricWaterProfile",2,ini.c_str());
        const auto percent=[&](const wchar_t* key,int fallback,int maximum) {
            const int value=static_cast<int>(GetPrivateProfileIntW(L"Experimental",key,fallback,ini.c_str()));
            return .01f*std::clamp(value,0,maximum);
        };
        WaterSettings result{mode,profile>=1 && profile<=Profiles.size() ? profile : 2u};
        result.slopeWeights={percent(L"WaterBroadWeight",139,300),percent(L"WaterMiddleWeight",46,300),
                             percent(L"WaterFineWeight",117,300),0.f};
        result.highlightWeights={percent(L"WaterBroadHighlightWeight",78,300),percent(L"WaterMiddleHighlightWeight",59,300),
                                 percent(L"WaterFineHighlightWeight",194,300),0.f};
        result.middlePersistence=percent(L"WaterMiddleOctavePersistence",48,80);
        result.finePersistence=percent(L"WaterFineOctavePersistence",49,80);
        return result;
    }();
    return settings;
}

float SeaState() {
    float wind=std::clamp(CWeather::Wind,0.f,1.f);
#ifdef RW_D3D9
    // A broad water surface responds to sustained wind. Smooth the gusts
    // over several seconds and keep vehicle wakes out of the sea state.
    CVector v;
    if(Re3PixelAirVelocity(nullptr,v)){
        static uint32 previous;
        static float filtered;
        const uint32 now=CTimer::GetTimeInMilliseconds();
        const uint32 dt=now-previous;
        if(!previous || dt>1000)filtered=wind;
        else if(dt)filtered+=(std::clamp(std::sqrt(v.x*v.x+v.y*v.y)/5.f,0.f,1.f)-filtered)*
                            (1.f-std::exp(-float(dt)*.00025f));
        previous=now;
        wind=.7f*wind+.3f*filtered;
    }
#endif
    const float rain=std::clamp(CWeather::Rain,0.f,1.f);
    const float weather=std::clamp(wind*.88f+rain*.26f,0.f,1.f);
    return weather*weather*(3.f-2.f*weather);
}

float WaveRadius(float seaState) {
    return CalmWaveRadius+(StormWaveRadius-CalmWaveRadius)*seaState;
}

struct DepthSample {
    int x = 0, y = 0, level = 0;
    uint32 stamp = 0;
    float shallow = 0.f;
    bool valid = false;
};
constexpr float DepthSampleStep = 2.f;
// The sampled disc and interpolation halo fit inside this rolling window.
// Preserve full coordinate, level and age checks when it moves or wraps.
constexpr uint32 DepthSide = 64;
static_assert((DepthSide & (DepthSide-1)) == 0);
static_assert(2.f*(BedSampleFadeEnd+2.f*DepthSampleStep) < DepthSide*DepthSampleStep);
std::array<DepthSample,DepthSide*DepthSide> depthCache{};

float ShallowAtGrid(int x, int y, float z, uint32 now) {
    const int level = int(std::lround(z*32.f));
    const auto key = (uint32(y)&(DepthSide-1))*DepthSide + (uint32(x)&(DepthSide-1));
    auto& sample = depthCache[key];
    if(sample.valid && sample.x==x && sample.y==y && sample.level==level && now-sample.stamp<2500)
        return sample.shallow;
    const float wx=x*DepthSampleStep, wy=y*DepthSampleStep;
    const int sectorX=CWorld::GetSectorIndexX(wx), sectorY=CWorld::GetSectorIndexY(wy);
    if(sectorX<0 || sectorX>=NUMSECTORS_X || sectorY<0 || sectorY>=NUMSECTORS_Y) return 0.f;
    CEntity* bed = nullptr;
    CColPoint hit{};
    const bool found = CWorld::ProcessVerticalLine(CVector(wx,wy,z-.04f),z-8.f,hit,bed,
                                                    true,false,false,false,false,false,nullptr);
    const float shallow = found && hit.normal.z>.55f ? std::max(0.f,1.f-(z-hit.point.z)/8.f) : 0.f;
    sample = {x,y,level,now,shallow,true};
    return shallow;
}

float ShallowAt(float x,float y,float z,uint32 now) {
    // Four-metre samples cover the bed. Refine to the actual mesh vertices at the shore.
    const int ix=int(std::floor(x/(2.f*DepthSampleStep))), iy=int(std::floor(y/(2.f*DepthSampleStep)));
    const float tx=x/(2.f*DepthSampleStep)-ix, ty=y/(2.f*DepthSampleStep)-iy;
    // Mesh vertices often land directly on a sample or a grid line.
    // Avoid collision probes for zero-weight neighbours.
    const auto row = [&](int y0) {
        const float left=ShallowAtGrid(2*ix,y0,z,now);
        return tx==0.f ? left : (1.f-tx)*left+tx*ShallowAtGrid(2*ix+2,y0,z,now);
    };
    const float top=row(2*iy);
    if(tx==0.f && ty==0.f) return top;
    const float estimate=ty==0.f ? top : top+(row(2*iy+2)-top)*ty;
    return estimate>.61f ? ShallowAtGrid(int(std::lround(x/DepthSampleStep)),int(std::lround(y/DepthSampleStep)),z,now) : estimate;
}

#ifdef RW_D3D9
IDirect3DTexture9* CopyFrameColour(IDirect3DDevice9& device,RwRaster*& raster,D3DFORMAT& format,
                                  unsigned scale,Float4& screen) {
    IDirect3DSurface9* source=nullptr;
    D3DSURFACE_DESC desc{};
    D3DVIEWPORT9 viewport{};
    if(FAILED(device.GetRenderTarget(0,&source))) return nullptr;
    IDirect3DTexture9* result=nullptr;
    if(SUCCEEDED(source->GetDesc(&desc)) && SUCCEEDED(device.GetViewport(&viewport)) &&
       !viewport.X && !viewport.Y && viewport.Width==desc.Width && viewport.Height==desc.Height) {
        const auto width=std::max(1u,unsigned(desc.Width)/scale);
        const auto height=std::max(1u,unsigned(desc.Height)/scale);
        if(raster && (unsigned(raster->width)!=width || unsigned(raster->height)!=height || format!=desc.Format)) {
            RwRasterDestroy(raster);
            raster=nullptr;
        }
        if(!raster) {
            raster=RwRasterCreate(width,height,0,rwRASTERTYPECAMERATEXTURE);
            format=desc.Format;
        }
        if(raster) {
            auto* texture=static_cast<IDirect3DTexture9*>(GETD3DRASTEREXT(raster)->texture);
            IDirect3DSurface9* destination=nullptr;
            if(texture && SUCCEEDED(texture->GetSurfaceLevel(0,&destination))) {
                // Use librw's reset-aware render raster and resolve outside the scene.
                if(SUCCEEDED(device.EndScene())) {
                    const auto copied=device.StretchRect(source,nullptr,destination,nullptr,
                                                          scale==1?D3DTEXF_NONE:D3DTEXF_LINEAR);
                    const auto resumed=device.BeginScene();
                    if(SUCCEEDED(copied) && SUCCEEDED(resumed)) {
                        screen={1.f/float(desc.Width),1.f/float(desc.Height),1.f,0.f};
                        result=texture;
                    }
                }
                destination->Release();
            }
        }
    }
    source->Release();
    return result;
}

#else
WaterTexture* CopyFrameColour(WaterDevice& device, FrameCopy& copy, Float4& screen)
{
    auto* context = rw::d3d::d3d11Globals.context;
    ComPtr<ID3D11RenderTargetView> target;
    context->OMGetRenderTargets(1,&target,nullptr);
    if (!target) return nullptr;
    D3D11_RENDER_TARGET_VIEW_DESC view{};
    target->GetDesc(&view);
    if ((view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2DMS &&
         view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2D) ||
        (view.ViewDimension == D3D11_RTV_DIMENSION_TEXTURE2D && view.Texture2D.MipSlice != 0)) return nullptr;
    ComPtr<ID3D11Resource> source;
    target->GetResource(&source);
    ComPtr<ID3D11Texture2D> sourceTexture;
    if (FAILED(source.As(&sourceTexture))) return nullptr;
    D3D11_TEXTURE2D_DESC desc{};
    sourceTexture->GetDesc(&desc);
    if (desc.ArraySize != 1) return nullptr;
    D3D11_VIEWPORT viewport{};
    if (!rw::d3d11::ReadSingleViewport(context, viewport) || viewport.TopLeftX != 0 || viewport.TopLeftY != 0 ||
        viewport.Width != float(desc.Width) || viewport.Height != float(desc.Height)) return nullptr;
    if (!copy.texture || copy.width != desc.Width || copy.height != desc.Height || copy.format != view.Format) {
        FrameCopy replacement;
        D3D11_TEXTURE2D_DESC resolved{};
        resolved.Width = desc.Width;
        resolved.Height = desc.Height;
        resolved.Format = view.Format;
        resolved.MipLevels = resolved.ArraySize = resolved.SampleDesc.Count = 1;
        resolved.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device.CreateTexture2D(&resolved,nullptr,&replacement.texture)) ||
            FAILED(device.CreateShaderResourceView(replacement.texture.Get(),nullptr,&replacement.view))) return nullptr;
        replacement.width = desc.Width;
        replacement.height = desc.Height;
        replacement.format = view.Format;
        copy = std::move(replacement);
    }
    if (desc.SampleDesc.Count > 1)
        context->ResolveSubresource(copy.texture.Get(),0,sourceTexture.Get(),0,view.Format);
    else
        context->CopySubresourceRegion(copy.texture.Get(),0,0,0,0,sourceTexture.Get(),0,nullptr);
    screen = {1.f/float(desc.Width),1.f/float(desc.Height),1.f,0.f};
    return copy.view.Get();
}

WaterTexture* CopyFrameDepth(WaterDevice& device, const FrameCopy& color)
{
    if (device.GetFeatureLevel() < D3D_FEATURE_LEVEL_10_1) return nullptr;
    auto* context = rw::d3d::d3d11Globals.context;
    ComPtr<ID3D11DepthStencilView> target;
    context->OMGetRenderTargets(0,nullptr,&target);
    if (!target) return nullptr;
    ComPtr<ID3D11Resource> resource;
    target->GetResource(&resource);
    ComPtr<ID3D11Texture2D> source;
    if (FAILED(resource.As(&source))) return nullptr;
    D3D11_TEXTURE2D_DESC desc{};
    source->GetDesc(&desc);
    if (desc.Width != color.width || desc.Height != color.height || desc.ArraySize != 1 ||
        desc.MipLevels != 1 || desc.Format != DXGI_FORMAT_D24_UNORM_S8_UINT) return nullptr;

    auto& copy = resources.opaqueDepth;
    if (!copy.texture || copy.width != desc.Width || copy.height != desc.Height ||
        copy.samples.Count != desc.SampleDesc.Count || copy.samples.Quality != desc.SampleDesc.Quality) {
        FrameCopy replacement;
        desc.Format = DXGI_FORMAT_R24G8_TYPELESS;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        if (desc.SampleDesc.Count > 1) {
            view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
        } else {
            view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            view.Texture2D.MipLevels = 1;
        }
        if (FAILED(device.CreateTexture2D(&desc,nullptr,&replacement.texture)) ||
            FAILED(device.CreateShaderResourceView(replacement.texture.Get(),&view,&replacement.view))) return nullptr;
        replacement.width = desc.Width;
        replacement.height = desc.Height;
        replacement.samples = desc.SampleDesc;
        copy = std::move(replacement);
    }
    context->CopyResource(copy.texture.Get(),source.Get());
    return copy.view.Get();
}
#endif

WaterTexture* CopyOpaqueScene(WaterDevice& device, Float4& screen) {
#ifdef RW_D3D11
    const auto& projection = gta2k::pixel::PresentedWorldProjection();
    const CVector camera = projection.valid ? CVector(projection.eye) : TheCamera.GetPosition();
    const CVector forward = projection.valid ? CVector(projection.forward) : TheCamera.GetForward();
    const bool perspective = projection.valid ? projection.perspective :
        Scene.camera && Scene.camera->projection == rw::Camera::PERSPECTIVE;
#else
    const auto camera = TheCamera.GetPosition();
    const auto forward = TheCamera.GetForward();
    const bool perspective = Scene.camera && Scene.camera->projection == rw::Camera::PERSPECTIVE;
#endif
    if(!perspective ||
       CWaterLevel::CalcDistanceToWater(camera.x,camera.y)>45.f) return nullptr;
    float level;
    const auto ahead=camera+forward*26.f;
    if(!CWaterLevel::WaterLevelAccordingToRectangles(camera.x,camera.y,&level) &&
       !CWaterLevel::WaterLevelAccordingToRectangles(ahead.x,ahead.y,&level)) return nullptr;
    if(camera.z-level<0.f || camera.z-level>42.f) return nullptr;
    const int ix=int(std::floor(camera.x/(2.f*DepthSampleStep)))*2;
    const int iy=int(std::floor(camera.y/(2.f*DepthSampleStep)))*2;
    const auto now=CTimer::GetTimeInMilliseconds();
    for(int x=-16;x<=16;x+=4)for(int y=-16;y<=16;y+=4) {
        if(ShallowAtGrid(ix+x,iy+y,level,now)<=.33f) continue;
#ifdef RW_D3D9
        return CopyFrameColour(device,resources.opaqueScene,resources.sceneFormat,1,screen);
#else
        return CopyFrameColour(device,resources.opaqueScene,screen);
#endif
    }
    return nullptr;
}

void EncodeShoreMap(const ShoreRaster& shore, unsigned char* destination, size_t pitch) {
    constexpr std::array<unsigned,5> kernel{1,2,3,2,1};
    constexpr unsigned kernelWeight=81;
    for(unsigned y=0;y<ShoreMapSize;++y) {
        auto* row = reinterpret_cast<DWORD*>(destination + y * pitch);
        for(unsigned x=0;x<ShoreMapSize;++x) {
            const unsigned offset=y*ShoreMapSize+x;
            unsigned height=0,coverage=0;
            if(shore.pixels[offset] || shore.bed[offset]) {
                for(unsigned ky=0;ky<kernel.size();++ky)for(unsigned kx=0;kx<kernel.size();++kx) {
                    const int iy=int(y)+int(ky)-2, ix=int(x)+int(kx)-2;
                    if(iy<0 || iy>=int(ShoreMapSize) || ix<0 || ix>=int(ShoreMapSize))continue;
                    const unsigned weight=kernel[ky]*kernel[kx];
                    const auto sample=shore.bed[iy*ShoreMapSize+ix];
                    height+=sample*weight;
                    if(sample)coverage+=weight;
                }
            }
            // Store coverage and premultiplied height so bilinear lookup can
            // reconstruct the bed through the edge of the mapped coast.
            row[x]=(DWORD(shore.contact[offset])<<24)|(DWORD(shore.pixels[offset])<<16)|
                   (((height+kernelWeight/2)/kernelWeight)<<8)|
                   ((255u*coverage+kernelWeight/2)/kernelWeight);
        }
    }
}

#ifdef RW_D3D11
struct ShoreMapUpdate final : rw::d3d11::SceneRenderTask {
    float x, y, level;
    ComPtr<ID3D11Resource> texture;
    std::vector<std::array<CVector,3>> triangles;

    void Execute(ID3D11DeviceContext* context) const override {
        ShoreRaster shore{x, y, level};
        for (const auto& triangle : triangles) shore.AddTriangle(triangle);
        shore.RasterizeContours();
        std::vector<DWORD> pixels(ShoreMapSize * ShoreMapSize);
        EncodeShoreMap(shore, reinterpret_cast<unsigned char*>(pixels.data()), ShoreMapSize * sizeof(DWORD));
        context->UpdateSubresource(texture.Get(), 0, nullptr, pixels.data(), ShoreMapSize * sizeof(DWORD), 0);
    }
};
#endif

Float4 UpdateShoreMap(WaterDevice& device) {
    const auto eye=TheCamera.GetPosition();
    const auto forward=TheCamera.GetForward();
    float level=0.f;
    bool found=false;
    for(float distance:{0.f,30.f,80.f,145.f}) {
        if(CWaterLevel::WaterLevelAccordingToRectangles(eye.x+distance*forward.x,eye.y+distance*forward.y,&level)) {
            found=true;
            break;
        }
    }
    if(!found || eye.z<level-2.f || eye.z>level+180.f) return {};
    const float originX=std::floor((eye.x+forward.x*44.f)/48.f)*48.f-ShoreMapSpan*.5f;
    const float originY=std::floor((eye.y+forward.y*44.f)/48.f)*48.f-ShoreMapSpan*.5f;
    const auto now=CTimer::GetTimeInMilliseconds();
    if(shoreMap[2]>0.f && std::abs(shoreMap[0]-originX)<=48.f && std::abs(shoreMap[1]-originY)<=48.f &&
       std::abs(shoreMap[3]-level)<.10f && now-shoreMapStamp<2000) return shoreMap;
#ifdef RW_D3D9
    if(!resources.shoreDistance &&
       FAILED(device.CreateTexture(ShoreMapSize,ShoreMapSize,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,
                                   &resources.shoreDistance,nullptr))) return {};
#else
    if (!resources.shoreDistance) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = ShoreMapSize;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> texture;
        if (FAILED(device.CreateTexture2D(&desc,nullptr,&texture)) ||
            FAILED(device.CreateShaderResourceView(texture.Get(),nullptr,&resources.shoreDistance))) return {};
    }
#endif

#ifdef RW_D3D9
    ShoreRaster shore{originX,originY,level+.035f};
    const auto emit = [&](const std::array<CVector,3>& triangle) { shore.AddTriangle(triangle); };
#else
    auto update = std::make_unique<ShoreMapUpdate>();
    update->x = originX;
    update->y = originY;
    update->level = level + .035f;
    resources.shoreDistance->GetResource(&update->texture);
    const auto emit = [&](const std::array<CVector,3>& triangle) { update->triangles.push_back(triangle); };
#endif
    std::unordered_set<CEntity*> visited;
    const int left=std::clamp(CWorld::GetSectorIndexX(originX),0,NUMSECTORS_X-1);
    const int right=std::clamp(CWorld::GetSectorIndexX(originX+ShoreMapSpan),0,NUMSECTORS_X-1);
    const int bottom=std::clamp(CWorld::GetSectorIndexY(originY),0,NUMSECTORS_Y-1);
    const int top=std::clamp(CWorld::GetSectorIndexY(originY+ShoreMapSpan),0,NUMSECTORS_Y-1);
    const auto visit = [&](CEntity* entity) {
        if (entity && entity->bUsesCollision && visited.insert(entity).second)
            VisitShoreTriangles(*entity, originX, originY, level + .035f, emit);
    };
    for(int y=bottom;y<=top;++y)for(int x=left;x<=right;++x) {
        auto* sector=CWorld::GetSector(x,y);
        for(auto list:{ENTITYLIST_BUILDINGS,ENTITYLIST_BUILDINGS_OVERLAP}) {
#ifdef RW_D3D9
            for(auto* node=sector->m_lists[list].first;node;node=node->next)
                visit(static_cast<CEntity*>(node->item));
#else
            const auto& members = gta2k::scene::ListMembers(sector->m_lists[list]);
            for (auto it = members.rbegin(); it != members.rend(); ++it) visit(it->entity);
#endif
        }
    }
#ifdef RW_D3D9
    shore.RasterizeContours();
    D3DLOCKED_RECT lock{};
    if(FAILED(resources.shoreDistance->LockRect(0,&lock,nullptr,0))) return {};
    EncodeShoreMap(shore, static_cast<unsigned char*>(lock.pBits), lock.Pitch);
    resources.shoreDistance->UnlockRect(0);
#else
    auto* context = rw::d3d::d3d11Globals.context;
    if (rw::d3d11::D3D11OwnedSceneActive())
        rw::d3d11::QueueSceneRenderTask(context, std::move(update), {});
    else
        update->Execute(context);
#endif
    shoreMap={originX,originY,1.f/ShoreMapSpan,level};
    shoreMapStamp=now;
    return shoreMap;
}

float PeriodicValueNoise(float u,float v,int columns,int rows,unsigned seed) {
    const float x=u*columns, y=v*rows;
    const int ix=int(std::floor(x)), iy=int(std::floor(y));
    const float fx=x-ix, fy=y-iy;
    const float sx=fx*fx*(3.f-2.f*fx), sy=fy*fy*(3.f-2.f*fy);
    const auto value=[&](int col,int row) {
        const unsigned key=seed+unsigned((col%columns+columns)%columns)*73856093u+
                                unsigned((row%rows+rows)%rows)*19349663u;
        return UnitNoise(key);
    };
    const float top=value(ix,iy)*(1.f-sx)+value(ix+1,iy)*sx;
    const float bottom=value(ix,iy+1)*(1.f-sx)+value(ix+1,iy+1)*sx;
    return top*(1.f-sy)+bottom*sy;
}

bool UploadWaveField(WaterDevice& device,WaterTexture** target,unsigned size,std::vector<Float4>& field) {
#ifdef RW_D3D9
    if(FAILED(device.CreateTexture(size,size,0,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,target,nullptr)))
        return false;
    auto& texture = **target;
#else
    std::vector<uint32> pixels;
    pixels.reserve(size*size*2);
    std::vector<D3D11_SUBRESOURCE_DATA> levels;
#endif
    const auto channel=[](float value) {
        return uint32(std::lround(std::clamp(value*.5f+.5f,0.f,1.f)*255.f));
    };
    for(unsigned level=0,side=size;side;side/=2,++level) {
#ifdef RW_D3D9
        D3DLOCKED_RECT rect{};
        if(FAILED(texture.LockRect(level,&rect,nullptr,0))) return false;
#else
        const auto offset = pixels.size();
        pixels.resize(offset+side*side);
        levels.push_back({pixels.data()+offset,side*4,0});
#endif
        for(unsigned y=0;y<side;++y) {
#ifdef RW_D3D9
            auto* row = reinterpret_cast<uint32*>(static_cast<char*>(rect.pBits)+y*rect.Pitch);
#else
            auto* row = pixels.data()+offset+y*side;
#endif
            for(unsigned x=0;x<side;++x) {
                const auto& v = field[y*side+x];
                row[x]=(channel(v[3])<<24)|(channel(v[0])<<16)|(channel(v[1])<<8)|channel(v[2]);
            }
        }
#ifdef RW_D3D9
        texture.UnlockRect(level);
#endif
        for(unsigned y=0;y<side/2;++y)for(unsigned x=0;x<side/2;++x) {
            const unsigned at=2*y*side+2*x;
            Float4 down{};
            for(unsigned c=0;c<down.size();++c)
                down[c]=(field[at][c]+field[at+1][c]+field[at+side][c]+field[at+side+1][c])*.25f;
            field[y*(side/2)+x]=down;
        }
    }
#ifdef RW_D3D11
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = size;
    desc.MipLevels = unsigned(levels.size());
    desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    ComPtr<ID3D11Texture2D> texture;
    return SUCCEEDED(device.CreateTexture2D(&desc,levels.data(),&texture)) &&
           SUCCEEDED(device.CreateShaderResourceView(texture.Get(),nullptr,target));
#else
    return true;
#endif
}

bool GenerateWindField(WaterDevice& device,WaterTexture** target) {
    constexpr unsigned size=128;
    std::vector<Float4> field(size*size);
    for(unsigned y=0;y<size;++y)for(unsigned x=0;x<size;++x) {
        const float u=(x+.5f)/size, v=(y+.5f)/size;
        const auto patch=[&](unsigned seed) {
            const float broad=PeriodicValueNoise(u,v,5,4,seed);
            const float breakup=PeriodicValueNoise(u,v,9,7,seed+97);
            return 1.6f*broad+.4f*breakup-1.f;
        };
        field[y*size+x]={patch(173),patch(581),patch(937),patch(1327)};
    }
    return UploadWaveField(device,target,size,field);
}

bool GenerateFourierField(WaterDevice& device, WaterTexture** target) {
    // Sparse inverse Fourier synthesis on a periodic tile. Each spatial mode
    // stores a height and its analytic partial derivatives in the RGB field.
    struct Mode { float x,y,phase,amplitude; };
    std::vector<Mode> modes;
    constexpr int upper=7;
    constexpr int lower=2;
    for(int y=-upper;y<=upper;++y)for(int x=1;x<=upper;++x) {
        const float length = std::sqrt(float(x*x+y*y));
        if(length<lower || length>upper) continue;
        const float facing = std::abs((float(x)*.86f+float(y)*.51f)/length);
        const unsigned key=unsigned((x+upper)*97+y+upper);
        const float amplitude = (.012f+.025f*UnitNoise(key+67))*(.27f+.73f*facing*facing)/length;
        modes.push_back({float(x),float(y),Tau*UnitNoise(key),amplitude});
    }
    std::vector<Float4> field(FieldSize*FieldSize);
    for(int y=0;y<FieldSize;++y)for(int x=0;x<FieldSize;++x) {
        auto& cell = field[y*FieldSize+x];
        for(const auto& wave:modes) {
            const float angle = Tau*(wave.x*x+wave.y*y)/FieldSize+wave.phase;
            const float derivative = wave.amplitude*std::cos(angle);
            cell[0] += derivative*wave.x;
            cell[1] += derivative*wave.y;
            cell[2] += wave.amplitude*std::sin(angle);
        }
    }
    for(auto& sample:field) sample={sample[0]*5.1f,sample[1]*5.1f,sample[2]*12.f,sample[2]*18.f};
    return UploadWaveField(device,target,FieldSize,field);
}

float PeriodicPerlin(float u,float v,int columns,int rows,unsigned seed) {
    constexpr float diagonal=.70710678f;
    constexpr std::array<std::array<float,2>,8> directions{{
        {1.f,0.f},{diagonal,diagonal},{0.f,1.f},{-diagonal,diagonal},
        {-1.f,0.f},{-diagonal,-diagonal},{0.f,-1.f},{diagonal,-diagonal}
    }};
    const float x=u*columns, y=v*rows;
    const int ix=int(std::floor(x)), iy=int(std::floor(y));
    const float fx=x-ix, fy=y-iy;
    const auto blend=[](float t){return t*t*t*(t*(t*6.f-15.f)+10.f);};
    const auto corner=[&](int dx,int dy) {
        const unsigned cx=(ix+dx+columns)%columns, cy=(iy+dy+rows)%rows;
        const auto key=seed+cx*73856093u+cy*19349663u;
        const auto& g=directions[unsigned(UnitNoise(key)*65535.f)&7u];
        return (fx-dx)*g[0]+(fy-dy)*g[1];
    };
    const float sx=blend(fx), sy=blend(fy);
    const float top=corner(0,0)*(1.f-sx)+corner(1,0)*sx;
    const float bottom=corner(0,1)*(1.f-sx)+corner(1,1)*sx;
    return top*(1.f-sy)+bottom*sy;
}

bool GenerateNoiseField(WaterDevice& device,WaterTexture** target,bool fine) {
    constexpr unsigned size=256;
    struct Octave { int columns,rows; unsigned seed; };
    constexpr std::array<Octave,5> middleOctaves{{{8,6,148},{15,11,272},{29,23,419},{55,43,631},{103,81,829}}};
    constexpr std::array<Octave,5> fineOctaves{{{7,9,77},{13,17,211},{25,31,329},{49,61,503},{95,117,719}}};
    const auto& octaves=fine?fineOctaves:middleOctaves;
    const float persistence=fine?Settings().finePersistence:Settings().middlePersistence;
    std::array<float,middleOctaves.size()> weights{};
    float amplitude=1.f, total=0.f;
    for(auto& weight:weights) {
        weight=amplitude;
        total+=weight;
        amplitude*=persistence;
    }
    std::vector<float> height(size*size);
    const auto noise=fine?PeriodicValueNoise:PeriodicPerlin;
    for(unsigned y=0;y<size;++y)for(unsigned x=0;x<size;++x) {
        const float u=(x+.5f)/size, v=(y+.5f)/size;
        const float bend=fine?.044f*(PeriodicValueNoise(u,v,7,5,153u)-.5f):0.f;
        float sum=0.f;
        for(unsigned i=0;i<octaves.size() && weights[i]>0.f;++i) {
            const auto& octave=octaves[i];
            const float n=noise(u+bend,v,octave.columns,octave.rows,octave.seed);
            const float ridge=1.f-std::abs(2.f*n-1.f);
            sum+=weights[i]*(fine?ridge*ridge-1.f/3.f:n);
        }
        height[y*size+x]=sum/total;
    }
    std::vector<Float4> field(size*size);
    for(unsigned y=0;y<size;++y)for(unsigned x=0;x<size;++x) {
        const unsigned left=(x+size-1)%size, right=(x+1)%size;
        const unsigned up=(y+size-1)%size, down=(y+1)%size;
        const float dx=height[y*size+right]-height[y*size+left];
        const float dy=height[down*size+x]-height[up*size+x];
        const float h=height[y*size+x];
        // Account for the half-sized texel interval used for the gradient.
        const float normalScale=fine?8.5f:15.f;
        field[y*size+x]={dx*normalScale,dy*normalScale,h*(fine?1.65f:3.25f),h*(fine?2.f:3.5f)};
    }
    return UploadWaveField(device,target,size,field);
}

#ifdef RW_D3D9
IDirect3DTexture9* WaterRasterTexture(RwTexture* texture) {
    auto* raster=texture ? RwTextureGetRaster(texture) : nullptr;
    // librw shares the D3D raster extension and retains the original
    // platform tag for compatible D3D8 dictionaries on the D3D9 backend.
    if(!raster || (raster->platform!=rw::PLATFORM_D3D8 && raster->platform!=rw::PLATFORM_D3D9))return nullptr;
    return static_cast<IDirect3DTexture9*>(GETD3DRASTEREXT(raster)->texture);
}
#else
bool GenerateShoreFoam(WaterDevice& device, WaterTexture** target) {
    constexpr unsigned size=128;
    // Layer broad foam patches, their feathered edges and porous fine detail.
    std::vector<Float4> field(size*size);
    for(unsigned y=0;y<size;++y)for(unsigned x=0;x<size;++x) {
        const float u=(x+.5f)/size, v=(y+.5f)/size;
        const float sx=u+.11f*(PeriodicPerlin(u,v,5,5,71u));
        const float sy=v+.16f*(PeriodicPerlin(u,v,5,4,43u));
        const float folded=PeriodicPerlin(sx,sy,9,19,7u)+.38f*PeriodicPerlin(sx,sy,19,34,17u);
        const float filament=std::clamp(1.f-std::abs(folded-.08f)*8.f,0.f,1.f);
        const float stipple=PeriodicValueNoise(sx,sy,41,49,127u);
        const float density=PeriodicValueNoise(sx,sy,6,11,37u);
        const float opacity=std::clamp((.16f+.64f*filament+.20f*stipple)*(.5f+.68f*density),0.f,1.f);
        field[y*size+x]={1.f,1.f,1.f,2.f*opacity-1.f};
    }
    return UploadWaveField(device,target,size,field);
}

bool GenerateBedDetail(WaterDevice& device,WaterTexture** target) {
    constexpr unsigned size=128;
    std::vector<Float4> field(size*size);
    for(unsigned y=0;y<size;++y)for(unsigned x=0;x<size;++x) {
        const float u=(x+.5f)/size, v=(y+.5f)/size;
        const float bend=PeriodicPerlin(u,v,5,5,325u);
        const float crossBend=PeriodicPerlin(u,v,11,9,417u);
        const float patch=std::clamp((PeriodicValueNoise(u,v,7,5,493u)-.30f)*2.5f,0.f,1.f);
        const float ridge=std::cos(Tau*(2.f*u+13.f*v)+6.2f*bend+3.7f*crossBend);
        const float cross=std::cos(Tau*(9.f*u-4.f*v)-4.8f*bend+4.1f*crossBend);
        const float silt=PeriodicValueNoise(u,v,13,14,617u)-.5f;
        const float grain=PeriodicValueNoise(u,v,43,47,589u)-.5f;
        const float ripples=ridge*patch+cross*(1.f-patch);
        const float sand=(.24f+.38f*std::abs(silt))*ripples+.80f*bend+.36f*silt+.18f*grain;
        const float gravel=PeriodicValueNoise(u,v,27,29,781u);
        const float deposit=.76f*bend+.38f*silt;
        field[y*size+x]={sand,deposit,2.f*gravel-1.f,0.f};
    }
    return UploadWaveField(device,target,size,field);
}

#endif

bool Prepare(WaterDevice& device) {
    if(!resources.attempted) {
        resources.attempted = true;
#ifdef RW_D3D9
        D3DCAPS9 caps{};
        if(SUCCEEDED(device.GetDeviceCaps(&caps)) && (caps.TextureFilterCaps&D3DPTFILTERCAPS_MINFANISOTROPIC))
            resources.normalAnisotropy=std::clamp(caps.MaxAnisotropy,1ul,4ul);
        if(FAILED(device.CreateVertexShader(reinterpret_cast<const DWORD*>(ParametricWaterVertex),&resources.vertex)) ||
           FAILED(device.CreatePixelShader(reinterpret_cast<const DWORD*>(ParametricWaterPixel),&resources.pixel)) ||
#else
        if(!rw::d3d11::PrepareWaterPipeline(&device) ||
#endif
           !GenerateFourierField(device,&resources.fields[0]) ||
           !GenerateNoiseField(device,&resources.fields[1],false) || !GenerateNoiseField(device,&resources.fields[2],true) ||
           !GenerateWindField(device,&resources.windField)
#ifdef RW_D3D11
           || !GenerateShoreFoam(device,&resources.shoreFoam) || !GenerateBedDetail(device,&resources.bedDetail)
#endif
           ) {
            Re3WaterShutdown();
            resources.attempted = true;
        }
#ifdef RW_D3D11
        else resources.ready = true;
#endif
    }
#ifdef RW_D3D9
    return resources.vertex != nullptr;
#else
    return resources.ready;
#endif
}

void SelectGrid(bool grid) {
#ifdef RW_D3D9
    const Float4 constants{grid?1.f:0.f,activeFlatOffset,activeWaveRadius*.56f,activeWaveRadius};
    rw::d3d::d3ddevice->SetVertexShaderConstantF(81,constants.data(),1);
#else
    rw::d3d11::SelectWaterGrid(rw::d3d::d3d11Globals.context,grid);
#endif
}

#if defined(RW_D3D11) || (defined(RW_D3D9) && defined(EXTENDED_PIPELINES))
RwCamera* CreateReflectionCamera(int size) {
    auto* colour=RwRasterCreate(size,size,32,rwRASTERTYPECAMERATEXTURE|rwRASTERFORMAT8888);
    auto* depth=RwRasterCreate(size,size,0,rwRASTERTYPEZBUFFER);
    auto* frame=RwFrameCreate();
    auto* camera=colour && depth && frame ? RwCameraCreate() : nullptr;
    if(!camera) {
        if(colour) RwRasterDestroy(colour);
        if(depth) RwRasterDestroy(depth);
        if(frame) RwFrameDestroy(frame);
        return nullptr;
    }
    RwCameraSetRaster(camera,colour);
    RwCameraSetZRaster(camera,depth);
    RwCameraSetFrame(camera,frame);
    RpWorldAddCamera(Scene.world,camera);
    return camera;
}

bool FindNightWaterLevel(const CVector& eye, const CVector& forward, float& level)
{
    for (const float distance : {18.f, 96.f, 230.f, 450.f, 0.f}) {
        const auto sample = eye + forward * distance;
        if (CWaterLevel::WaterLevelAccordingToRectangles(sample.x, sample.y, &level) &&
            CWaterLevel::CalcDistanceToWater(sample.x, sample.y) < 48.f)
            return eye.z >= level + .25f && eye.z <= level + 410.f;
    }
    return false;
}

// A reflection already on the GPU can outlive several world publications.
bool ReusePlanarCamera(const RwCamera* camera, const CVector& eye, const CVector& forward,
                       const CVector& up, const RwV2d& window, const RwV2d& offset, float level, uint32 now)
{
    if (!camera || !planarCached || std::abs(level - planarLevel) >= .05f) return false;
    if (now - planarStamp < 80) return true;
    if (now - planarStamp >= 170) return false;
#ifdef RW_D3D11
    const auto& pose = resources.planarPose;
    const auto& cachedWindow = resources.planarWindow;
    const auto& cachedOffset = resources.planarOffset;
#else
    const auto& pose = *camera->getFrame()->getLTM();
    const auto& cachedWindow = camera->viewWindow;
    const auto& cachedOffset = camera->viewOffset;
#endif
    return std::abs(cachedWindow.x - window.x * 1.12f) < .003f &&
        std::abs(cachedWindow.y - window.y * 1.12f) < .003f &&
        std::abs(cachedOffset.x - offset.x) < .003f &&
        std::abs(cachedOffset.y - offset.y) < .003f &&
        (CVector(pose.pos) - eye).MagnitudeSqr() < 9.f &&
        DotProduct(CVector(pose.at), forward) > .998f &&
        DotProduct(CVector(pose.up), up) > .998f;
}

#ifdef RW_D3D11
static rw::d3d11::MeshVisibility ReflectionFrustum(const rw::FrustumPlane (&planes)[6])
{
    rw::d3d11::MeshVisibility visibility;
    visibility.projection = rw::d3d11::MeshProjection::Frustum;
    for (unsigned i = 0; i < std::size(visibility.planes); ++i) {
        const auto& plane = planes[i].plane;
        const auto& normal = plane.normal;
        visibility.planes[i][0] = normal.x;
        visibility.planes[i][1] = normal.y;
        visibility.planes[i][2] = normal.z;
        visibility.planes[i][3] = -plane.distance;
    }
    return visibility;
}

template<class Pool, class Visitor>
bool VisitReflectionBuildingSources(Pool* pool, const rw::d3d11::MeshVisibility& frustum,
                                    const CVector& eye, float level, const Visitor& visit)
{
    if (!pool) return true;
    auto visibility = frustum;
    for (int i = 0; i < pool->GetSize(); ++i) {
        auto* entity = pool->GetSlot(i);
        if (!entity || !entity->bIsVisible || !entity->m_rwObject ||
            RwObjectGetType(entity->m_rwObject) != rpATOMIC) continue;
        auto* atomic = entity->GetAtomic();
        if (!(atomic->getFlags() & rw::Atomic::RENDER) || !atomic->geometry ||
            !atomic->geometry->instData || !atomic->getFrame() || !atomic->getPipeline()) continue;
        auto centre = entity->GetBoundCentre();
        const float radius = entity->GetBoundRadius();
        if (centre.z + radius < level) continue;
        centre.z = 2.f * level - centre.z;
        if ((centre - eye).MagnitudeSqr() > SQR(PlanarRange + radius)) continue;
        visibility.center[0] = centre.x;
        visibility.center[1] = centre.y;
        visibility.center[2] = centre.z;
        visibility.radius = radius;
        auto* model = CModelInfo::GetModelInfo(entity->GetModelIndex());
        if (model && model->GetModelType() == MITYPE_TIME) {
            auto* timed = static_cast<CTimeModelInfo*>(model);
            if (!CClock::GetIsTimeInRange(timed->GetTimeOn(), timed->GetTimeOff())) continue;
        }
        if (!visit(*entity, *atomic, visibility)) return false;
    }
    return true;
}

}

namespace gta2k::lod {
struct WaterReflectionPlan final : rw::d3d11::ComponentScene {
    std::shared_ptr<const rw::d3d11::ReflectedBuildings> buildings;
    rw::d3d11::MeshVisibility frustum;
    rw::d3d11::PlanarReflectionCamera camera;
    rw::RawMatrix sampleProjection;
    RwV2d window, offset;
    CVector eye;
    float nearClip;
    int hour = 0;
    struct Command { size_t row; bool draw; };
    std::vector<Command> commands;
    bool complete = true, visible = false;

    bool Project(const rw::d3d11::ReflectedBuilding& building, rw::d3d11::MeshVisibility& bounds) const
    {
        const float level = camera.level;
        if (!building.VisibleAtHour(hour) || building.centre[2] + building.radius < level) return false;
        const CVector centre(building.centre[0], building.centre[1], 2.f * level - building.centre[2]);
        if ((centre - eye).MagnitudeSqr() > SQR(PlanarRange + building.radius)) return false;
        bounds.center[0] = centre.x;
        bounds.center[1] = centre.y;
        bounds.center[2] = centre.z;
        bounds.radius = building.radius;
        return true;
    }

    void Prepare()
    {
        auto bounds = frustum;
        for (size_t i = 0; i < buildings->rows.size(); ++i) {
            const auto& building = *buildings->rows[i];
            if (!Project(building, bounds)) continue;
            if (bounds.Includes()) {
                if (!building.part.mesh.drawable) {
                    complete = false;
                    return;
                }
                commands.push_back({i, true});
                visible = true;
            } else if (visible && building.part.mesh.drawable &&
                building.part.pipeline == rw::d3d11::ComponentPipeline::Standard)
                commands.push_back({i, false});
        }
    }

    void Visit(rw::d3d11::ComponentVisitor& visitor) const override
    {
        for (const auto& command : commands) {
            const auto& building = *buildings->rows[command.row];
            if (command.draw) {
                visitor.SelectSurface(building.surface);
                visitor.Draw(building.part, -1);
            } else visitor.InheritComponentSampler(building.part);
        }
    }

    bool Matches(const std::shared_ptr<const rw::d3d11::ReflectedBuildings>& rows,
                 const rw::d3d11::MeshVisibility& projection, const CVector& origin,
                 float waterLevel, int clockHour) const
    {
        return buildings == rows && hour == clockHour && camera.level == waterLevel &&
            eye.x == origin.x && eye.y == origin.y && eye.z == origin.z &&
            !std::memcmp(frustum.planes, projection.planes, sizeof(frustum.planes));
    }
};
static std::shared_ptr<const WaterReflectionPlan> selectedReflection;

void CaptureWaterReflectionPlan(const gta2k::pixel::WorldProjection& view, std::shared_ptr<WaterReflectionPlan>& result)
{
    result.reset();
    if (!view.valid || !view.perspective) return;
    if (CTimeCycle::GetSunDirection().z >= .035f) return;
    const CVector eye(view.eye), forward(view.forward), up(view.up);
    float level;
    if (!FindNightWaterLevel(eye, forward, level) ||
        ReusePlanarCamera(resources.planarCamera, eye, forward, up, view.window,
                          view.offset, level, CTimer::GetTimeInMilliseconds())) return;
    gta2k::scene::PublishReflectedBuildings();
    auto buildings = gta2k::scene::CurrentReflectedBuildings();
    if (!buildings) return;

    result = std::make_shared<WaterReflectionPlan>();
    auto& scene = *result;
    scene.camera.pose = view.pose;
    scene.camera.fogClip = scene.camera.farClip = PlanarRange;
    scene.camera.level = level;
    scene.window = {view.window.x * 1.12f, view.window.y * 1.12f};
    scene.offset = view.offset;
    scene.nearClip = view.nearClip;
    scene.buildings = std::move(buildings);
    scene.eye = eye;
    scene.hour = CClock::GetHours();
}

void PrepareWaterReflectionPlan(WaterReflectionPlan& plan)
{
    rw::V3d corners[8];
    rw::FrustumPlane planes[6];
    auto& camera = plan.camera;
    rw::BuildPerspectiveCameraFrustum(camera.pose, plan.window, plan.offset, plan.nearClip,
                                      camera.farClip, corners, planes);
    rw::d3d11::BuildCameraMatrices(camera.pose, plan.window, plan.offset, plan.nearClip, camera.farClip,
                                 true, camera.view, camera.projection);
    rw::RawMatrix::mult(&plan.sampleProjection, &camera.view, &camera.projection);
    plan.frustum = ReflectionFrustum(planes);
    plan.Prepare();
}

void SelectWaterReflectionPlan(std::shared_ptr<const WaterReflectionPlan> plan)
{
    selectedReflection = std::move(plan);
}
}

namespace {
bool TrySubmitPublishedReflection(const rw::d3d11::MeshVisibility& frustum, const CVector& eye, float level, bool& submitted)
{
    if (!rw::d3d11::OwnsMeshDraws()) return false;
    auto view = gta2k::scene::CurrentReflectedBuildings();
    if (!view) return false;
    const int hour = CClock::GetHours();
    auto scene = gta2k::lod::selectedReflection;
    if (!scene || !scene->Matches(view, frustum, eye, level, hour)) {
        // Legacy presentation can change the camera or load a mesh after
        // publication. Preserve its native reflection order for those frames.
        auto fallback = std::make_shared<gta2k::lod::WaterReflectionPlan>();
        fallback->buildings = std::move(view);
        fallback->frustum = frustum;
        fallback->eye = eye;
        fallback->camera.level = level;
        fallback->hour = hour;
        fallback->Prepare();
        scene = std::move(fallback);
    }
    if (!scene->complete) return false;
    if (!scene->visible) return true;
    submitted = rw::d3d11::SubmitComponentScene(std::move(scene), {}, Re3PixelD3D11SurfaceFrame());
    return submitted;
}

bool DrawLiveReflectedBuildings(const rw::d3d11::MeshVisibility& frustum, const CVector& eye, float level)
{
    bool submitted = false;
    const auto draw = [&](CEntity& entity, RpAtomic& atomic, const rw::d3d11::MeshVisibility& visibility) {
        if (!submitted && !visibility.Includes()) return true;
        Re3PixelSelectWorldEmission(&entity);
        if (rw::d3d11::PublishResidentProjection(&atomic, visibility)) submitted = true;
        else if (visibility.Includes()) {
            atomic.getPipeline()->render(&atomic);
            submitted = true;
        }
        return true;
    };
    VisitReflectionBuildingSources(CPools::GetBuildingPool(), frustum, eye, level, draw);
    VisitReflectionBuildingSources(CPools::GetTreadablePool(), frustum, eye, level, draw);
    return submitted;
}

bool TrySubmitDetachedReflection(RwCamera&, const CVector&, float level, bool& drawn);

bool DrawPlanarCamera(RwCamera* camera, const CVector& eye, float level)
{
    auto* mainCamera=Scene.camera;
    const auto& input = gta2k::pixel::PresentedWorldProjection();
    RwMatrix pose = input.valid ? input.pose : *RwFrameGetLTM(RwCameraGetFrame(mainCamera));
    camera->getFrame()->transform(&pose,rw::COMBINEREPLACE);
    RwV2d window = input.valid ? input.window : *RwCameraGetViewWindow(mainCamera);
    window.x*=1.12f;
    window.y*=1.12f;
    RwCameraSetViewWindow(camera,&window);
    RwV2d offset = input.valid ? input.offset : *RwCameraGetViewOffset(mainCamera);
    RwCameraSetViewOffset(camera, &offset);
    RwCameraSetNearClipPlane(camera, input.valid ? input.nearClip : RwCameraGetNearClipPlane(mainCamera));
    RwCameraSetFarClipPlane(camera,PlanarRange);
    RwCameraEndUpdate(mainCamera);
    RwRGBA clear{0,0,0,0};
    camera->clear(&clear,rwCAMERACLEARIMAGE|rwCAMERACLEARZ);
    bool submitted = false;
    if (RwCameraBeginUpdate(camera)) {
        rw::RawMatrix projection{};
        rw::RawMatrix::mult(&projection,&camera->devView,&camera->devProj);
        auto* context=rw::d3d::d3d11Globals.context;
        if (rw::d3d11::BeginWaterPlanarCapture(context,&projection,level)) {
            const rw::RenderState states[]{rw::CULLMODE,rw::FOGENABLE,rw::SRCBLEND,rw::DESTBLEND,
                                           rw::ZWRITEENABLE,rw::ZTESTENABLE,rw::ALPHATESTFUNC,
                                           rw::ALPHATESTREF,rw::VERTEXALPHA};
            const uint32 values[]{rw::CULLNONE,FALSE,rw::BLENDSRCALPHA,rw::BLENDINVSRCALPHA,
                                  TRUE,TRUE,rw::ALPHAGREATEREQUAL,140,FALSE};
            std::array<uint32,std::size(states)> savedState{};
            for (unsigned i=0;i<std::size(states);++i) {
                savedState[i]=rw::GetRenderState(states[i]);
                rw::SetRenderState(states[i],values[i]);
            }
            void* savedRaster=rw::GetRenderStatePtr(rw::TEXTURERASTER);
            const auto frustum = ReflectionFrustum(camera->frustumPlanes);
            if (!TrySubmitPublishedReflection(frustum, eye, level, submitted))
                submitted = DrawLiveReflectedBuildings(frustum, eye, level);
            Re3PixelSelectWorldEmission(nullptr);
            rw::d3d11::EndWaterPlanarCapture(context);
            Re3DrawWaterReflectionCoronas(camera,level,PlanarRange);
            for (unsigned i=0;i<std::size(states);++i) rw::SetRenderState(states[i],savedState[i]);
            rw::SetRenderStatePtr(rw::TEXTURERASTER,savedRaster);
        }
        RwCameraEndUpdate(camera);
    }
    RwCameraBeginUpdate(mainCamera);
    if (submitted) {
        resources.planarPose = *camera->getFrame()->getLTM();
        resources.planarWindow = window;
        resources.planarOffset = offset;
        rw::RawMatrix::mult(&resources.planarProjection, &camera->devView, &camera->devProj);
    }
    return submitted;
}
#endif

#ifdef RW_D3D9
bool EnsurePlanarShaders() {
    if(!resources.planarAttempted) {
        auto* device=rw::d3d::d3ddevice;
        if(!device)return false;
        resources.planarAttempted=true;
        device->CreateVertexShader(reinterpret_cast<const DWORD*>(WaterPlanarVertex),&resources.planarVertex);
        device->CreatePixelShader(reinterpret_cast<const DWORD*>(WaterPlanarPixel),&resources.planarPixel);
    }
    return resources.planarVertex && resources.planarPixel;
}
#endif
bool CaptureNightScenery(const CVector& eye,uint32 now, bool* retained) {
    float level=0.f;
#ifdef RW_D3D11
    const auto& input = gta2k::pixel::PresentedWorldProjection();
    const CVector forward = input.valid ? CVector(input.forward) : TheCamera.GetForward();
    const CVector up = input.valid ? CVector(input.up) : TheCamera.GetUp();
#else
    const auto forward = TheCamera.GetForward();
    const auto up = TheCamera.GetUp();
#endif
    if (!FindNightWaterLevel(eye, forward, level)) return false;
#ifdef RW_D3D9
    if(!resources.planarCamera && EnsurePlanarShaders())
        resources.planarCamera=CreateReflectionCamera(512);
#else
    if(!resources.planarCamera) resources.planarCamera=CreateReflectionCamera(512);
#endif
    auto* camera=resources.planarCamera;
    if(!camera) return false;
#ifdef RW_D3D11
    const auto& window = input.valid ? input.window : Scene.camera->viewWindow;
    const auto& offset = input.valid ? input.offset : Scene.camera->viewOffset;
#else
    const auto& window = Scene.camera->viewWindow;
    const auto& offset = Scene.camera->viewOffset;
#endif
    if (ReusePlanarCamera(camera, eye, forward, up, window, offset, level, now)) return true;
#ifdef RW_D3D9
    CustomPipes::WaterPlanarCapture capture{resources.planarVertex,resources.planarPixel,level,PlanarRange};
    planarCached=CustomPipes::Re3PipelineWaterPlanarRender(camera,capture);
#else
    bool drawn = false;
    if (!TrySubmitDetachedReflection(*camera, eye, level, drawn)) {
        if (retained) *retained = false;
        drawn = DrawPlanarCamera(camera, eye, level);
    }
    planarCached = drawn;
#endif
    planarStamp=now;
    planarLevel=level;
    return planarCached;
}
#endif
}

namespace {
struct ReflectionLight {
    CVector position;
    float size, range;
    uint8 r, g, b, fade;
};

struct ReflectionView {
    CVector eye, right, up, forward;
    float level, range;

    ReflectionView(const RwCamera& camera, float waterLevel, float drawRange)
        : ReflectionView(*camera.getFrame()->getLTM(), waterLevel, drawRange) {}

    ReflectionView(const RwMatrix& pose, float waterLevel, float drawRange)
        : level(waterLevel), range(drawRange)
    {
        eye = pose.pos;
        right = pose.right;
        up = pose.up;
        forward = pose.at;
    }

    template<class Visible, class Emit>
    bool Quad(const ReflectionLight& lamp, const Visible& visible, const Emit& emit) const
    {
        CVector centre(lamp.position.x, lamp.position.y, 2.f * level - lamp.position.z);
        const auto offset = centre - eye;
        const float depth = DotProduct(forward, offset);
        const float limit = Min(lamp.range, range);
        if (depth <= 1.f || depth >= limit) return false;
        const float size = Max(lamp.size * .85f, depth * .0018f);
        if (!visible(centre, size * 1.5f)) return false;
        // Nudge the bulb towards the camera so it does not fight its fixture.
        centre -= offset * (Min(.45f, depth * .01f) / depth);
        const float fade = Min(1.f, 2.f * (limit - depth) / limit);
        const auto alpha = static_cast<uint8>(lamp.fade * fade);
        const auto dx = right * size, dy = up * size;
        for (int corner = 0; corner < 4; ++corner) {
            const float u = float(corner & 1), v = float(corner >> 1);
            emit(centre + dx * (2.f * u - 1.f) + dy * (1.f - 2.f * v), u, v, alpha);
        }
        return true;
    }
};

template<class Visitor>
void VisitReflectionLights(float level, const Visitor& visit)
{
    const auto* coronas = CCoronas::GetWaterReflectionCoronas();
    for (int i = 0; i < NUMCORONAS; ++i) {
        const auto& lamp = coronas[i];
        if (lamp.id > CCoronas::SUN_CORONA && lamp.fadeAlpha && lamp.coors.z > level && lamp.texture)
            visit(ReflectionLight{lamp.coors, lamp.size, lamp.drawDist, lamp.red, lamp.green, lamp.blue, lamp.fadeAlpha});
    }
}

#ifdef RW_D3D11
class ReflectedCoronas final : public rw::scene::ImmediateStream {
    std::vector<ReflectionLight> lights;
    ReflectionView view;
    rw::d3d11::MeshVisibility frustum;

public:
    ReflectedCoronas(const RwCamera& camera, float waterLevel, float drawRange)
        : ReflectedCoronas(*camera.getFrame()->getLTM(), ReflectionFrustum(camera.frustumPlanes),
                           waterLevel, drawRange) {}

    ReflectedCoronas(const RwMatrix& pose, const rw::d3d11::MeshVisibility& bounds, float waterLevel, float drawRange)
        : view(pose, waterLevel, drawRange), frustum(bounds)
    {
        VisitReflectionLights(waterLevel, [&](const ReflectionLight& lamp) { lights.push_back(lamp); });
    }

    void Record(const Draw& draw) const override
    {
        constexpr unsigned batchSize = 32;
        rw::scene::ImmediateMesh mesh;
        mesh.vertices.reserve(batchSize * 4);
        mesh.indices.reserve(batchSize * 6);
        const auto flush = [&] {
            if (mesh.indices.empty()) return;
            draw(mesh);
            mesh.vertices.clear();
            mesh.indices.clear();
        };
        auto bounds = frustum;
        for (const auto& lamp : lights) {
            const auto base = static_cast<uint16>(mesh.vertices.size());
            if (!view.Quad(lamp, [&](const CVector& centre, float radius) {
                bounds.center[0] = centre.x;
                bounds.center[1] = centre.y;
                bounds.center[2] = centre.z;
                bounds.radius = radius;
                return bounds.Includes();
            }, [&](const CVector& vertex, float u, float v, uint8 alpha) {
                mesh.vertices.push_back({vertex.x, vertex.y, vertex.z, u, v, lamp.r, lamp.g, lamp.b, alpha});
            })) continue;
            for (unsigned corner : {0, 1, 2, 2, 1, 3})
                mesh.indices.push_back(static_cast<uint16>(base + corner));
            if (mesh.vertices.size() == batchSize * 4) flush();
        }
        flush();
    }
};

bool TrySubmitDetachedReflection(RwCamera& target, const CVector& eye, float level, bool& drawn)
{
    const auto& plan = gta2k::lod::selectedReflection;
    const auto& view = gta2k::pixel::PresentedWorldProjection();
    if (!plan || !plan->complete || !view.valid ||
        plan->hour != CClock::GetHours() || plan->camera.level != level ||
        plan->eye.x != eye.x || plan->eye.y != eye.y || plan->eye.z != eye.z ||
        plan->window.x != view.window.x * 1.12f || plan->window.y != view.window.y * 1.12f ||
        plan->offset.x != view.offset.x || plan->offset.y != view.offset.y ||
        plan->nearClip != view.nearClip) return false;
    const auto& pose = plan->camera.pose;
    const auto same = [](const rw::V3d& a, const rw::V3d& b) {
        return a.x == b.x && a.y == b.y && a.z == b.z;
    };
    if (!same(pose.pos, view.pose.pos) || !same(pose.right, view.pose.right) ||
        !same(pose.up, view.pose.up) || !same(pose.at, view.pose.at)) return false;
    if (!plan->visible) return true;

    std::shared_ptr<const rw::scene::ImmediateStream> coronas;
    auto* glow = gpCoronaTexture[CCoronas::TYPE_NORMAL];
    if (glow) coronas = std::make_shared<ReflectedCoronas>(pose, plan->frustum, level, PlanarRange);
    if (!rw::d3d11::SubmitPlanarReflection(target, plan->camera, plan, Re3PixelD3D11SurfaceFrame(),
                                          std::move(coronas), glow)) return false;
    resources.planarPose = pose;
    resources.planarWindow = plan->window;
    resources.planarOffset = plan->offset;
    resources.planarProjection = plan->sampleProjection;
    drawn = true;
    return true;
}
#endif
}

void Re3DrawWaterReflectionCoronas(RwCamera* camera,float level,float range){
    using namespace rw;
    if(!gpCoronaTexture[CCoronas::TYPE_NORMAL])return;
    SetRenderState(ZWRITEENABLE,FALSE);
    SetRenderState(VERTEXALPHA,TRUE);
    SetRenderState(ALPHATESTREF,0);
    SetRenderState(DESTBLEND,BLENDONE);
    SetRenderStatePtr(TEXTURERASTER,RwTextureGetRaster(gpCoronaTexture[CCoronas::TYPE_NORMAL]));
#ifdef RW_D3D11
    if (rw::d3d11::CanSubmitImmediateMesh()) {
        rw::Matrix identity;
        identity.setIdentity();
        if (rw::d3d11::SubmitImmediateShape(std::make_shared<ReflectedCoronas>(*camera, level, range), identity, true))
            return;
    }
#endif
    static constexpr int batch=64;
    RwIm3DVertex vertices[batch*4]{};
    struct BatchIndices { RwImVertexIndex values[batch*6]; };
    static auto indices=[] {
        BatchIndices result{};
        for(int i=0;i<batch;++i){
            const int offsets[]={0,1,2,2,1,3};
            for(int j=0;j<6;++j)result.values[i*6+j]=RwImVertexIndex(i*4+offsets[j]);
        }
        return result;
    }();
    int count=0;
    auto flush=[&]{
        if(count && RwIm3DTransform(vertices,count,nullptr,rwIM3D_VERTEXUV|rwIM3D_VERTEXRGBA)){
            RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST,indices.values,count/4*6);
            RwIm3DEnd();
        }
        count=0;
    };
    const ReflectionView view(*camera, level, range);
    VisitReflectionLights(level, [&](const ReflectionLight& lamp) {
        view.Quad(lamp, [&](const CVector& centre, float radius) {
            const RwSphere bounds{{centre.x, centre.y, centre.z}, radius};
            return RwCameraFrustumTestSphere(camera, &bounds) != rwSPHEREOUTSIDE;
        }, [&](const CVector& pos, float u, float v, uint8 alpha) {
            auto& vertex = vertices[count++];
            RwIm3DVertexSetPos(&vertex, pos.x, pos.y, pos.z);
            RwIm3DVertexSetRGBA(&vertex, lamp.r, lamp.g, lamp.b, alpha);
            RwIm3DVertexSetU(&vertex, u);
            RwIm3DVertexSetV(&vertex, v);
        });
        if(count==batch*4) flush();
    });
    flush();
}

#ifdef RW_D3D9
namespace {
struct SwellFrame {
    uint32 clock;
    float storm;
    gta2k::water::Spectrum waves;
};
SwellFrame swells{};
bool swellReady=false;

const SwellFrame& CurrentSwells() {
    const uint32 now=CTimer::GetTimeInMilliseconds();
    if(!swellReady || swells.clock!=now) {
        const auto& profile=Profiles[Settings().profile-1];
        const float storm=SeaState();
        swells={now,storm,gta2k::water::BuildSpectrum({float(now)*.001f,storm,WaveRadius(storm),
            profile.swellHeight,profile.swellFrequency,profile.crestCompression})};
        swellReady=true;
    }
    return swells;
}
}

bool Re3WaterBuoyancyLevel(float x,float y,float z,float* level,bool touching) {
#ifdef INTEGRATED_BETA
    // Never initialize renderer resources from a physics query. An explicit
    // graphics override alone does not opt a stock player into mod physics.
    extern bool Re3PixelWaterEnabled();
    if(resources.vertex && Settings().mode!=0 && Re3PixelWaterEnabled()) {
        if(!CWaterLevel::GetWaterLevelNoWaves(x,y,z,level)) return false;
        const auto& frame=CurrentSwells();
        const float shallow=ShallowAt(x,y,*level,frame.clock);
        *level+=gta2k::water::SurfaceRise(frame.waves,x,y,shallow);
        if(!touching && *level-z>3.f) { *level=0.f; return false; }
        return true;
    }
#endif
    return CWaterLevel::GetWaterLevel(x,y,z,level,touching);
}
#endif

bool Re3WaterPrepareSurface() {
#ifdef RW_D3D9
    auto* device = rw::d3d::d3ddevice;
#else
    auto* device = rw::d3d::d3d11Globals.d3ddevice;
#endif
    // The launcher stores PixelGFX in the active profile. Keep explicit
    // standalone overrides, but sample the live switch on every water pass.
    bool enabled=Settings().mode>0;
#if defined(RW_D3D9) && defined(INTEGRATED_BETA)
    extern bool Re3PixelWaterEnabled();
    if(Settings().mode<0)enabled=Re3PixelWaterEnabled();
#endif
#ifdef RW_D3D9
    // Keep the native water path during a dictionary change or device reset.
    if(!enabled || !device || !WaterRasterTexture(gpWaterTex) || !WaterRasterTexture(gpWakeOldTex))return false;
    return Prepare(*device);
#else
    return enabled && device && Prepare(*device);
#endif
}

float Re3WaterWaveDrawDistance(float original) {
    return Re3WaterPrepareSurface() ? std::max(original,WaveRadius(SeaState())+WaveTileMargin) : original;
}

static void CaptureWaterEnvironment(bool* retained)
{
    skyVisible=false;
#if defined(RW_D3D11) || (defined(RW_D3D9) && defined(EXTENDED_PIPELINES))
    planarVisible=false;
#ifdef RW_D3D9
    reflectionVisible=false;
#endif
    if(!Scene.camera || !Scene.world || !Re3WaterPrepareSurface()) return;
#ifdef RW_D3D11
    const auto& input = gta2k::pixel::PresentedWorldProjection();
    const CVector eye = input.valid ? CVector(input.eye) : TheCamera.GetPosition();
#else
    const auto eye = TheCamera.GetPosition();
#endif
    const auto now=CTimer::GetTimeInMilliseconds();
    const float night=std::clamp((-CTimeCycle::GetSunDirection().z+.035f)*8.f,0.f,1.f);
    planarNight=night*night*(3.f-2.f*night);
    if(planarNight>0.f && Scene.camera->projection==rw::Camera::PERSPECTIVE) {
        planarVisible=CaptureNightScenery(eye,now,retained);
        if(planarVisible) return;
    }else{
        planarCached=false;
    }
#ifdef RW_D3D9
    if(CWaterLevel::CalcDistanceToWater(eye.x,eye.y)>60.f) return;
    const auto ahead=eye+TheCamera.GetForward()*18.f;
    float level=0.f;
    if(!CWaterLevel::WaterLevelAccordingToRectangles(ahead.x,ahead.y,&level) &&
       !CWaterLevel::WaterLevelAccordingToRectangles(eye.x,eye.y,&level)) return;
    if(eye.z<level-.3f || eye.z>level+48.f) return;
    const CVector origin(ahead.x,ahead.y,level+.45f);
    const CVector previous(reflectionProbe[0],reflectionProbe[1],reflectionProbe[2]);
    if(reflectionProbe[3]>0.f && now-reflectionStamp<195 && (origin-previous).MagnitudeSqr()<64.f) {
        reflectionVisible=true;
        return;
    }
    if(!resources.reflectionCamera) resources.reflectionCamera=CreateReflectionCamera(256);
    if(!resources.reflectionCamera) return;
    reflectionVisible=CustomPipes::Re3PipelineWaterSphereRender(resources.reflectionCamera,origin);
    reflectionProbe={origin.x,origin.y,origin.z,reflectionVisible?1.f:0.f};
    reflectionStamp=now;
#endif
#endif
}

#ifdef RW_D3D9
void* Re3WaterVehicleReflection(float level,float relativeVP[16]) {
#ifdef EXTENDED_PIPELINES
    if(!relativeVP || !std::isfinite(level) || !Scene.camera || !Scene.world ||
       Scene.camera->projection!=rw::Camera::PERSPECTIVE || !Scene.camera->getFrame())return nullptr;
    const auto eye=Scene.camera->getFrame()->getLTM()->pos;
    if(eye.z<=level || eye.z-level>24.f)return nullptr;
    auto* pool=CPools::GetVehiclePool();
    if(!pool)return nullptr;
    constexpr float range=32.f;
    bool nearby=false;
    for(int i=0;i<pool->GetSize();++i){
        auto* v=pool->GetSlot(i);
        if(!v || !v->m_rwObject || !v->bIsVisible)continue;
        if((v->GetPosition()-CVector(eye)).MagnitudeSqr()<range*range){nearby=true;break;}
    }
    if(!nearby || !EnsurePlanarShaders())return nullptr;
    // Keep sea-level caching and the moving vehicle pass independent.
    if(!resources.vehicleCamera)resources.vehicleCamera=CreateReflectionCamera(512);
    auto* camera=resources.vehicleCamera;
    if(!camera)return nullptr;
    CustomPipes::WaterPlanarCapture pass{resources.planarVertex,resources.planarPixel,level,range,true};
    rw::d3d::flushCache();
    if(!CustomPipes::Re3PipelineWaterPlanarRender(camera,pass))return nullptr;
    rw::RawMatrix vp{};
    rw::RawMatrix::mult(&vp,&camera->devView,&camera->devProj);
    std::memcpy(relativeVP,&vp,16*sizeof(float));
    for(unsigned i=0;i<4;i++)
        relativeVP[12+i]+=eye.x*relativeVP[i]+eye.y*relativeVP[4+i]+eye.z*relativeVP[8+i];
    return GETD3DRASTEREXT(RwCameraGetRaster(camera))->texture;
#else
    return nullptr;
#endif
}
#endif

void Re3WaterCaptureEnvironment() { CaptureWaterEnvironment(nullptr); }

#ifdef RW_D3D11
bool Re3WaterCapturePublishedEnvironment()
{
    bool retained = true;
    CaptureWaterEnvironment(&retained);
    return retained;
}
#endif

void Re3WaterCaptureSky() {
    if(!Scene.camera || Scene.camera->projection!=rw::Camera::PERSPECTIVE || !Re3WaterPrepareSurface()) return;
#ifdef RW_D3D11
    const auto& input = gta2k::pixel::PresentedWorldProjection();
    const CVector eye = input.valid ? CVector(input.eye) : TheCamera.GetPosition();
#else
    const auto eye = TheCamera.GetPosition();
#endif
    if(CWaterLevel::CalcDistanceToWater(eye.x,eye.y)>190.f) return;
    Float4 screen{};
#ifdef RW_D3D9
    skyVisible=CopyFrameColour(*rw::d3d::d3ddevice,resources.skyScene,resources.skyFormat,2,screen)!=nullptr;
#else
    skyVisible=CopyFrameColour(*rw::d3d::d3d11Globals.d3ddevice,resources.skyScene,screen)!=nullptr;
#endif
}

Re3WaterSurfaceScope::Re3WaterSurfaceScope(const RwRGBA& tint,float flatOffset) {
    if(!Scene.camera || Scene.camera->projection!=rw::Camera::PERSPECTIVE || !Re3WaterPrepareSurface()) return;
#ifdef RW_D3D9
    auto* device = rw::d3d::d3ddevice;
#else
    auto* device = rw::d3d::d3d11Globals.d3ddevice;
#endif
    Float4 screen{};
    auto* scene=CopyOpaqueScene(*device,screen);
    const auto distanceMap=UpdateShoreMap(*device);
#ifdef RW_D3D9
    auto* reflection=reflectionVisible ? static_cast<IDirect3DTexture9*>(
        GETD3DRASTEREXT(RwCameraGetRaster(resources.reflectionCamera))->texture) : nullptr;
    auto* sky=skyVisible ? static_cast<IDirect3DTexture9*>(GETD3DRASTEREXT(resources.skyScene)->texture) : nullptr;
    auto* planar=planarVisible ? static_cast<IDirect3DTexture9*>(
        GETD3DRASTEREXT(RwCameraGetRaster(resources.planarCamera))->texture) : nullptr;
    const std::array<IDirect3DTexture9*,11> textures{
        resources.fields[0],resources.fields[1],scene,WaterRasterTexture(gpWakeOldTex),resources.shoreDistance,
        resources.fields[2],reflection,WaterRasterTexture(gpWaterTex),sky,resources.windField,planar
    };
    for(unsigned i=0;i<saved.size();++i) {
        device->GetTexture(i+1,&saved[i].texture);
        auto sampler=i==2 || i==4 || i==6 || i==8 || i==10?SceneSampler:WaterSampler;
        if((i==1 || i==5) && resources.normalAnisotropy>1) {
            sampler[2]=D3DTEXF_ANISOTROPIC;
            sampler[6]=resources.normalAnisotropy;
        }
        for(unsigned state=0;state<SamplerStates.size();++state) {
            device->GetSamplerState(i+1,SamplerStates[state],&saved[i].settings[state]);
            device->SetSamplerState(i+1,SamplerStates[state],sampler[state]);
        }
        device->SetTexture(i+1,textures[i]);
    }

#else
    auto* sky = skyVisible ? resources.skyScene.view.Get() : nullptr;
    auto* planar = planarVisible ? static_cast<WaterTexture*>(
        GETD3DRASTEREXT(RwCameraGetRaster(resources.planarCamera))->srv) : nullptr;
    auto* depth = scene ? CopyFrameDepth(*device,resources.opaqueScene) : nullptr;
    const unsigned depthSamples = depth ? resources.opaqueDepth.samples.Count : 0;
    if (!depth) screen[2]=0;
    const std::array<WaterTexture*,rw::d3d11::WaterTextureCount> textures{
        resources.fields[0],resources.fields[1],depth?scene:nullptr,resources.shoreFoam,resources.shoreDistance,
        resources.fields[2],nullptr,resources.bedDetail,sky,resources.windField,planar,
        depthSamples==1?depth:nullptr,depthSamples>1?depth:nullptr
    };
#endif

#ifdef RW_D3D11
    const auto& input = gta2k::pixel::PresentedWorldProjection();
    const CVector camera = input.valid ? CVector(input.eye) : TheCamera.GetPosition();
#else
    const auto camera = TheCamera.GetPosition();
#endif
    const float time = float(CTimer::GetTimeInMilliseconds()) * .001f;
    const auto sun = CTimeCycle::GetSunDirection();
    auto lightDirection=sun;
    constexpr float rgb = 1.f/255.f;
    const float rain = std::clamp(CWeather::Rain,0.f,1.f);
#ifdef RW_D3D9
    const auto& frame=CurrentSwells();
    const float storm=frame.storm;
#else
    const float storm=SeaState();
#endif
    const float cloud=std::clamp(CWeather::CloudCoverage,0.f,1.f);
    const float daylight=std::clamp((sun.z+.04f)*8.f,0.f,1.f)*(1.f-.7f*cloud)*(1.f-.7f*rain);
    const float moonlight=Re3PixelSkyBodies() ? std::clamp((-sun.z-.04f)*6.f,0.f,1.f)*
        (1.f-std::clamp(std::max(cloud,CWeather::Foggyness),0.f,1.f))*.32f : 0.f;
    if(moonlight>0.f) lightDirection=-sun;
    const Float4 lightColour=moonlight>0.f ? Float4{.68f,.80f,1.f,moonlight} :
        Float4{CTimeCycle::GetSunCoreRed()*rgb,CTimeCycle::GetSunCoreGreen()*rgb,CTimeCycle::GetSunCoreBlue()*rgb,daylight};
    const float fogStart = std::max(35.f,CTimeCycle::GetFogStart());
    const auto& settings=Settings();
    const auto& profile=Profiles[settings.profile-1];
    activeFlatOffset = flatOffset;
    activeWaveRadius=WaveRadius(storm);
#ifdef RW_D3D11
    const gta2k::water::SpectrumInput spectrum{time, storm, activeWaveRadius,
        profile.swellHeight, profile.swellFrequency, profile.crestCompression};
#endif
    Float4 probe{};
#ifdef RW_D3D9
    probe=reflectionProbe;
    probe[3]=reflection?1.f:0.f;
#endif
#ifdef RW_D3D11
    auto view = input.valid ? input.view : Scene.camera->devView;
    auto projection = input.valid ? input.projection : Scene.camera->devProj;
#else
    const auto& view = Scene.camera->devView;
    const auto& projection = Scene.camera->devProj;
#endif
    const float projX=.5f*projection.right.x, projY=-.5f*projection.up.y;
    const std::array<Float4,18> constants{{
        {camera.x,camera.y,camera.z,time},
        {CTimeCycle::GetSkyTopRed()*rgb,CTimeCycle::GetSkyTopGreen()*rgb,CTimeCycle::GetSkyTopBlue()*rgb,rain},
        {CTimeCycle::GetSkyBottomRed()*rgb,CTimeCycle::GetSkyBottomGreen()*rgb,CTimeCycle::GetSkyBottomBlue()*rgb,0.f},
        {lightDirection.x,lightDirection.y,lightDirection.z,daylight},
        lightColour,
        {CTimeCycle::GetFogRed()*rgb,CTimeCycle::GetFogGreen()*rgb,CTimeCycle::GetFogBlue()*rgb,fogStart},
        {tint.red*rgb,tint.green*rgb,tint.blue*rgb,std::max(fogStart+30.f,CTimeCycle::GetFarClip())},
        {profile.rippleScale,profile.broadRipple,profile.fineRipple,storm},
        screen,distanceMap,probe,settings.slopeWeights,settings.highlightWeights,
        {},{ShoreBedRange,sky?1.f:0.f,1.f/resources.normalAnisotropy,0.f},
        {view.right.x*projX,view.up.x*projX,view.at.x*projX,.5f+.5f*projection.at.x},
        {view.right.y*projY,view.up.y*projY,view.at.y*projY,.5f-.5f*projection.at.y},
        {view.right.z,view.up.z,view.at.z,0.f}
    }};
#ifdef RW_D3D9
    const auto& waves = frame.waves;
    auto pixelConstants = constants;
    // The sky capture precedes the weather composite. Light the waves from
    // the same channel as the wet road instead of baking it into the probe.
    const auto& event=pixel_storm::storm;
    const float flash=event.light();
    if(flash>0.f){
        CVector toward(event.x-camera.x,event.y-camera.y,event.z-camera.z+125.f);
        toward.Normalise();
        pixelConstants[3]={toward.x,toward.y,toward.z,daylight};
        pixelConstants[4]={.76f,.85f,1.f,1.35f*flash};
        for(int i=0;i<3;i++){
            const float light=flash*(.68f+.16f*i);
            pixelConstants[1][i]+=.45f*light;
            pixelConstants[2][i]+=.34f*light;
            pixelConstants[5][i]+=.25f*light;
            pixelConstants[6][i]+=.12f*light;
        }
    }
    pixelConstants[13] = waves.crestWeights;
    device->SetVertexShaderConstantF(80,constants[0].data(),1);
    device->SetVertexShaderConstantF(82,waves.axes[0].data(),unsigned(waves.axes.size()));
    device->SetVertexShaderConstantF(86,waves.strengths[0].data(),unsigned(waves.strengths.size()));
    device->SetPixelShaderConstantF(16,pixelConstants[0].data(),unsigned(pixelConstants.size()));
    device->SetPixelShaderConstantF(34,waves.ocean[0].data(),unsigned(waves.ocean.size()));
    const Float4 citySettings{planarLevel,planar?planarNight:0.f,PlanarRange,planarNight};
    device->SetPixelShaderConstantF(45,citySettings.data(),1);
    if(planar) {
        auto* camera=resources.planarCamera;
        rw::RawMatrix viewProjection{};
        rw::RawMatrix::mult(&viewProjection,&camera->devView,&camera->devProj);
        device->SetPixelShaderConstantF(46,reinterpret_cast<const float*>(&viewProjection),4);
    }
    SelectGrid(false);
    rw::d3d::parametricWaterVS = resources.vertex;
    rw::d3d::parametricWaterPS = resources.pixel;
#else
    rw::RawMatrix viewProjection{};
    rw::RawMatrix::mult(&viewProjection,&view,&projection);
    rw::d3d11::WaterPixelConstants pixelConstants{};
    std::copy(constants.begin(),constants.end(),pixelConstants.begin());
    pixelConstants[29]={planarLevel,planar?planarNight:0.f,PlanarRange,planarNight};
    if (planar)
        std::memcpy(pixelConstants.data()+30, &resources.planarProjection, sizeof(resources.planarProjection));
    pixelConstants.back()={projection.at.z,projection.pos.z,float(depthSamples),0.f};
    const Float4 grid{0.f, flatOffset, activeWaveRadius * .56f, activeWaveRadius};
    rw::d3d11::BeginWaterPipeline(rw::d3d::d3d11Globals.context,&viewProjection,pixelConstants,spectrum,grid,textures.data());
    SelectGrid(false);
#endif
    RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE,&vertexAlpha);
    RwRenderStateGet(rwRENDERSTATESRCBLEND,&sourceBlend);
    RwRenderStateGet(rwRENDERSTATEDESTBLEND,&destinationBlend);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,reinterpret_cast<void*>(TRUE));
    RwRenderStateSet(rwRENDERSTATESRCBLEND,reinterpret_cast<void*>(rwBLENDSRCALPHA));
    RwRenderStateSet(rwRENDERSTATEDESTBLEND,reinterpret_cast<void*>(rwBLENDINVSRCALPHA));
    active = true;
}

void Re3WaterSurfaceScope::End() {
    if(!active) return;
    active = false;
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,reinterpret_cast<void*>(uintptr_t(vertexAlpha)));
    RwRenderStateSet(rwRENDERSTATESRCBLEND,reinterpret_cast<void*>(uintptr_t(sourceBlend)));
    RwRenderStateSet(rwRENDERSTATEDESTBLEND,reinterpret_cast<void*>(uintptr_t(destinationBlend)));
#ifdef RW_D3D9
    rw::d3d::parametricWaterVS = nullptr;
    rw::d3d::parametricWaterPS = nullptr;
    auto* device = rw::d3d::d3ddevice;
    for(unsigned i=0;i<saved.size();++i) {
        device->SetTexture(i+1,saved[i].texture);
        if(saved[i].texture) saved[i].texture->Release();
        saved[i].texture = nullptr;
        for(unsigned state=0;state<SamplerStates.size();++state)
            device->SetSamplerState(i+1,SamplerStates[state],saved[i].settings[state]);
    }
#else
    rw::d3d11::EndWaterPipeline(rw::d3d::d3d11Globals.context);
#endif
}
Re3WaterSurfaceScope::~Re3WaterSurfaceScope() { End(); }

namespace {
struct WaterBedSamples {
    CVector camera = TheCamera.GetPosition();
    uint32 now = CTimer::GetTimeInMilliseconds();
    float end = std::min(activeWaveRadius, BedSampleFadeEnd);
    float start = std::min(end - 8.f, BedSampleFadeStart);

    float At(float wx, float wy, float z) const
    {
        const float dx = wx - camera.x, dy = wy - camera.y;
        const float distanceSquared = dx*dx + dy*dy;
        if (distanceSquared >= end*end) return 0.f;
        const float fade = std::clamp((std::sqrt(distanceSquared)-start)/(end-start),0.f,1.f);
        return ShallowAt(wx,wy,z,now)*(1.f-fade*fade*(3.f-2.f*fade));
    }
};
}

#ifdef RW_D3D11
void Re3WaterCaptureGrid(rw::d3d11::WaterGridTile& tile, const RwRGBA* colours, float x, float y, float z)
{
    tile = {};
    const WaterBedSamples bed;
    static_assert(GridSide == 17 && NativeGridSide == 9 && GridStep == 2);
    tile.origin = {x,y,z-activeFlatOffset,0.f};
    static_assert(sizeof(RwRGBA) == sizeof(tile.wake[0]));
    std::memcpy(tile.wake.data(), colours, NativeGridSide*NativeGridSide*sizeof(RwRGBA));
    const float dx = bed.camera.x - std::clamp(bed.camera.x, x, x+WaterTileSize);
    const float dy = bed.camera.y - std::clamp(bed.camera.y, y, y+WaterTileSize);
    if (dx*dx + dy*dy < bed.end*bed.end)
        for (unsigned row=0; row<GridSide; ++row)
            for (unsigned column=0; column<GridSide; ++column)
                tile.depth[row*GridSide+column] = bed.At(x+row*GridStep, y+column*GridStep, z);
}

void Re3WaterSubmitTiles(std::shared_ptr<const rw::d3d11::WaterTileSubmission> scene)
{
    const bool restore = !scene->grids.empty();
    if (restore) SelectGrid(true);
    rw::d3d11::SubmitWaterTiles(std::move(scene));
    if (restore) SelectGrid(false);
}
#endif

bool Re3WaterDrawGrid(const RwRGBA* colours,float x,float y,float z) {
#ifdef RW_D3D9
    if(!rw::d3d::parametricWaterVS) return false;
#else
    if(!rw::d3d11::WaterVertexShader()) return false;
    if (rw::d3d11::CanDrawWaterGrid()) {
        rw::d3d11::WaterGridTile tile{};
        Re3WaterCaptureGrid(tile,colours,x,y,z);
        SelectGrid(true);
        rw::d3d11::DrawWaterGrid(tile);
        SelectGrid(false);
        return true;
    }
#endif
    const WaterBedSamples bed;
    static auto indices = [] {
        std::array<RwImVertexIndex,GridCells*GridCells*6> result{};
        unsigned k=0;
        for(unsigned i=0;i<GridCells;++i)for(unsigned j=0;j<GridCells;++j) {
            const auto a = static_cast<RwImVertexIndex>(GridSide*i+j);
            result[k++]=a; result[k++]=a+GridSide+1; result[k++]=a+1;
            result[k++]=a; result[k++]=a+GridSide; result[k++]=a+GridSide+1;
        }
        return result;
    }();
    std::array<RwIm3DVertex,GridSide*GridSide> grid{};
    for(unsigned row=0;row<GridSide;++row)for(unsigned column=0;column<GridSide;++column) {
        const unsigned i=row*GridSide+column;
        const auto& a=colours[(row/2)*NativeGridSide+column/2];
        const auto& b=colours[((row+1)/2)*NativeGridSide+(column+1)/2];
        const float wx=x+row*GridStep, wy=y+column*GridStep;
        RwIm3DVertexSetPos(&grid[i],wx,wy,z-activeFlatOffset);
        RwIm3DVertexSetU(&grid[i],bed.At(wx,wy,z));
        RwIm3DVertexSetRGBA(&grid[i],(a.red+b.red)/2,(a.green+b.green)/2,(a.blue+b.blue)/2,(a.alpha+b.alpha)/2);
    }
    SelectGrid(true);
    const bool drawn = RwIm3DTransform(grid.data(),unsigned(grid.size()),nullptr,rwIM3D_VERTEXUV) != nullptr;
    if(drawn) {
        RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST,indices.data(),unsigned(indices.size()));
        RwIm3DEnd();
    }
    SelectGrid(false);
    return drawn;
}

void Re3WaterShutdown() {
#ifdef RW_D3D9
    if(resources.vertex) resources.vertex->Release();
    if(resources.pixel) resources.pixel->Release();
    if(resources.planarVertex) resources.planarVertex->Release();
    if(resources.planarPixel) resources.planarPixel->Release();
#endif
    for(auto* texture:resources.fields) if(texture) texture->Release();
    if(resources.windField) resources.windField->Release();
#ifdef RW_D3D11
    if(resources.shoreFoam) resources.shoreFoam->Release();
#endif
    if(resources.shoreDistance) resources.shoreDistance->Release();
#ifdef RW_D3D11
    if(resources.bedDetail) resources.bedDetail->Release();
#endif
#ifdef RW_D3D9
    if(resources.opaqueScene) RwRasterDestroy(resources.opaqueScene);
    if(resources.skyScene) RwRasterDestroy(resources.skyScene);
    const std::array cameras{resources.reflectionCamera,resources.planarCamera,resources.vehicleCamera};
#else
    const std::array cameras{resources.planarCamera};
    rw::d3d11::ReleaseWaterPipeline();
#endif
    for(auto* camera:cameras) {
        if(!camera) continue;
        if(camera->world) RpWorldRemoveCamera(camera->world,camera);
        auto* colour=RwCameraGetRaster(camera);
        auto* depth=RwCameraGetZRaster(camera);
        auto* frame=RwCameraGetFrame(camera);
        RwCameraSetRaster(camera,nullptr);
        RwCameraSetZRaster(camera,nullptr);
        RwCameraSetFrame(camera,nullptr);
        RwCameraDestroy(camera);
        RwRasterDestroy(colour);
        RwRasterDestroy(depth);
        RwFrameDestroy(frame);
    }
    resources = {};
    depthCache = {};
#ifdef RW_D3D9
    swellReady=false;
#endif
    shoreMap = {};
    shoreMapStamp = 0;
#ifdef RW_D3D9
    reflectionProbe = {};
    reflectionStamp = 0;
    reflectionVisible = false;
#endif
    planarVisible = false;
    planarCached = false;
    planarStamp = 0;
    planarLevel = 0.f;
    planarNight = 0.f;
    skyVisible = false;
}
#else
Re3WaterSurfaceScope::Re3WaterSurfaceScope(const RwRGBA&,float) {}
Re3WaterSurfaceScope::~Re3WaterSurfaceScope() = default;
void Re3WaterSurfaceScope::End() {}
bool Re3WaterPrepareSurface() { return false; }
float Re3WaterWaveDrawDistance(float original) { return original; }
void Re3WaterCaptureEnvironment() {}
void Re3WaterCaptureSky() {}
bool Re3WaterDrawGrid(const RwRGBA*,float,float,float) { return false; }
void Re3WaterShutdown() {}
#endif
