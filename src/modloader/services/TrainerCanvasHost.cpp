#include "common.h"
#include "TrainerCanvasHost.h"
#ifdef VICE_CITY_TRAINER
#include "VcTrainerNative.h"
#endif
#include "RwHelper.h"
#include "Sprite2d.h"
#include "Hud.h"
#include "Radar.h"
#include "main.h"
#include <map>
#include <vector>
#include <cstring>
#include <cmath>
namespace {std::map<uint64_t,RwTexture*> textures;uint64_t next=0;}
uint64_t Re3TrainerTexture(void*,const uint8_t* pixels,uint32_t width,uint32_t height,uint32_t stride){
    if(!pixels||!width||!height||width>4096||height>4096||stride<width*4)return 0;RwImage* image=nullptr;RwTexture* texture=nullptr;
    try{image=RwImageCreate(width,height,32);if(!image)return 0;RwImageAllocatePixels(image);if(!image->pixels){RwImageDestroy(image);return 0;}for(uint32_t y=0;y<height;++y)memcpy(image->pixels+y*image->stride,pixels+size_t(y)*stride,width*4);
        int32 w,h,depth,format;RwImageFindRasterFormat(image,rwRASTERTYPETEXTURE,&w,&h,&depth,&format);auto* raster=RwRasterCreate(w,h,depth,format);if(!raster){RwImageDestroy(image);return 0;}const bool copied=RwRasterSetFromImage(raster,image)!=nullptr;RwImageDestroy(image);image=nullptr;if(!copied){RwRasterDestroy(raster);return 0;}
        texture=RwTextureCreate(raster);if(!texture){RwRasterDestroy(raster);return 0;}RwTextureSetFilterMode(texture,rwFILTERLINEAR);RwTextureSetAddressing(texture,rwTEXTUREADDRESSCLAMP);const auto handle=++next;if(!handle){RwTextureDestroy(texture);return 0;}textures.emplace(handle,texture);return handle;
    }catch(...){if(image)RwImageDestroy(image);if(texture)RwTextureDestroy(texture);return 0;}
}
void Re3TrainerTextureRelease(void*,uint64_t handle){const auto found=textures.find(handle);if(found!=textures.end()){RwTextureDestroy(found->second);textures.erase(found);}}
uint64_t Re3TrainerIcon(void*,uint32_t kind){
#ifdef VICE_CITY_TRAINER
    CSprite2d* sprite=vc_trainer::Icon(kind);
#else
    CSprite2d* sprite=nullptr;if(kind>=0x10000u){auto index=kind-0x10000u;if(index==0||index>=RADAR_SPRITE_COUNT)index=RADAR_SPRITE_SAVE;sprite=CRadar::RadarSprites[index];}else switch(kind){case RE3_TRAINER_FIST:sprite=&CHud::Sprites[HUD_FIST];break;case RE3_TRAINER_WEAPON_ICON:sprite=&CRadar::WeaponSprite;break;case RE3_TRAINER_COPCAR:sprite=&CRadar::CopcarSprite;break;case RE3_TRAINER_NORTH:sprite=&CRadar::NorthSprite;break;case RE3_TRAINER_CENTRE:sprite=&CRadar::CentreSprite;break;case RE3_TRAINER_SPRAY:sprite=&CRadar::SpraySprite;break;case RE3_TRAINER_SNIPER:sprite=&CHud::Sprites[HUD_SITESNIPER];break;case RE3_TRAINER_SAVE:sprite=&CRadar::SaveSprite;break;case RE3_TRAINER_JOEY:sprite=&CRadar::JoeySprite;break;case RE3_TRAINER_PAGER_ICON:sprite=&CHud::Sprites[HUD_PAGER];break;case RE3_TRAINER_LUIGI:sprite=&CRadar::LuigiSprite;break;default:return 0;}
#endif
    if(!sprite||!sprite->m_pTexture||!sprite->m_pTexture->raster)return 0;auto* image=sprite->m_pTexture->raster->toImage();if(!image)return 0;image->convertTo32();const auto handle=Re3TrainerTexture(nullptr,image->pixels,image->width,image->height,image->stride);RwImageDestroy(image);return handle;
}
void Re3TrainerTriangles(void*,uint64_t handle,const Re3TrainerVertex* source,uint32_t count){if(!source||!count||count>60000||count%3||!Scene.camera)return;const auto found=textures.find(handle);if(handle&&found==textures.end())return;
    try{std::vector<RwIm2DVertex> vertices(count);const auto z=RwCameraGetNearClipPlane(Scene.camera),reciprocal=1.f/z;for(unsigned i=0;i<count;++i){const auto& s=source[i];if(!std::isfinite(s.x)||!std::isfinite(s.y)||!std::isfinite(s.u)||!std::isfinite(s.v))return;auto& v=vertices[i];RwIm2DVertexSetScreenX(&v,s.x);RwIm2DVertexSetScreenY(&v,s.y);RwIm2DVertexSetScreenZ(&v,RwIm2DGetNearScreenZ());RwIm2DVertexSetCameraZ(&v,z);RwIm2DVertexSetRecipCameraZ(&v,reciprocal);RwIm2DVertexSetIntRGBA(&v,s.r,s.g,s.b,s.a);RwIm2DVertexSetU(&v,s.u,reciprocal);RwIm2DVertexSetV(&v,s.v,reciprocal);}
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER,handle?found->second->raster:nullptr);RwIm2DRenderPrimitive(rwPRIMTYPETRILIST,vertices.data(),int(count));
    }catch(...){}
}
void Re3TrainerCanvasRelease(){for(auto& value:textures)RwTextureDestroy(value.second);textures.clear();}
