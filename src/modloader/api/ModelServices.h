#pragma once
#include "RncPlugin.h"
#include "common.h"
#include <rpmatfx.h>
#include "NodeName.h"

// All allocations and mutations go through the engine's RenderWare instance.
// Never pass vector storage or CRT-owned allocations between static runtimes.
struct ModelServices {
    decltype(&RpAtomicGetGeometry) geometry;
    decltype(&RpGeometryCreate) createGeometry;
    decltype(&RpAtomicSetGeometry) attach;
    decltype(&RpClumpForAllAtomics) visit;
    decltype(&RpMaterialSetTexture) assign;
    decltype(&RpMaterialSetColor) colour;
    decltype(&RpMatFXMaterialGetEffects) effects;
    decltype(&RpMatFXMaterialSetEnvMapCoefficient) reflection;
    const char* (*name)(RpAtomic*);
    RpMaterial* (*createMaterial)();
    RpMaterial* (*cloneMaterial)(RpMaterial*);
    int (*append)(RpGeometry*,RpMaterial*);
    void (*dropMaterial)(RpMaterial*);
    void (*dropGeometry)(RpGeometry*);
    void (*bounds)(RpGeometry*);
    void (*lock)(RpGeometry*,unsigned);
    void (*unlock)(RpGeometry*);
    RwImage* (*readImage)(RwRaster*);
    RwImage* (*createImage)(int,int,int);
    RwRaster* (*createRaster)(RwImage*);
    void (*dropImage)(RwImage*);
    void (*setImage)(RpMaterial*,RwRaster*,const char*);
    int primaryLimit, secondaryLimit;
};
using ModelHook = void (*)(const ModelServices&,const char*,RpAtomic*,int);
using VehicleHook = void (*)(const ModelServices&,const char*,RpClump*,RwTexture*(*)());

#ifdef RNC_PLUGIN_NAME
static thread_local const ModelServices* api;
#else
#include "ModelInfo.h"
inline const ModelServices& modelServices() {
    static const ModelServices host{
        RpAtomicGetGeometry,RpGeometryCreate,RpAtomicSetGeometry,RpClumpForAllAtomics,
        RpMaterialSetTexture,RpMaterialSetColor,RpMatFXMaterialGetEffects,RpMatFXMaterialSetEnvMapCoefficient,
        [](RpAtomic* a)->const char* { return GetFrameNodeName(RpAtomicGetFrame(a)); },
        [] { return rw::Material::create(); },
        [](RpMaterial* m) { return m->clone(); },
        [](RpGeometry* g,RpMaterial* m)->int { return g->matList.appendMaterial(m); },
        [](RpMaterial* m) { m->destroy(); },
        [](RpGeometry* g) { g->destroy(); },
        [](RpGeometry* g) { g->calculateBoundingSphere(); },
        [](RpGeometry* g,unsigned flags) { g->lock(flags); },
        [](RpGeometry* g) { g->unlock(); },
        [](RwRaster* r) { auto* im=r->toImage(); if(im)im->convertTo32(); return im; },
        [](int w,int h,int d) { auto* im=rw::Image::create(w,h,d); if(im)im->allocate(); return im; },
        [](RwImage* im) { return rw::Raster::createFromImage(im); },
        [](RwImage* im) { im->destroy(); },
        [](RpMaterial* m,RwRaster* raster,const char* name) {
            auto* texture=RwTextureCreate(raster);
            if(!texture){RwRasterDestroy(raster);return;}
            RwTextureSetName(texture,name);
            RwTextureSetFilterMode(texture,rwFILTERLINEAR);
            RwTextureSetAddressing(texture,rwTEXTUREADDRESSWRAP);
            RpMaterialSetTexture(m,texture);
            RwTextureDestroy(texture);
        },
        NUM_FIRST_MATERIALS,NUM_SECOND_MATERIALS
    };
    return host;
}
#endif
