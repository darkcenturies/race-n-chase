#include "MenuNavigationHost.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "common.h"
#include "CollectionFeatures.h"
#include "MenuHost.h"
#include "MenuFlowHost.h"
#include "MenuService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Upstate.h"
#include "GameResourcePath.h"
#include "Frontend.h"
#include "Font.h"
#include "Text.h"
#include "Sprite2d.h"
#include "RwHelper.h"
#include "Timer.h"
#include "main.h"
#include <filesystem>
#include <map>
#include <array>
#include <algorithm>
#include <cstring>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
std::map<uint64_t,RwImage*> images;
std::map<uint64_t,CSprite2d*> textures;
uint64_t nextHandle=0;
const Re3MenuService* Service(){
 if (!CollectionFeatures::GtaMenu()) return nullptr;

    const auto* api=Re3GetModApi(1);if(!api)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(api->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(menu) || !campaign->menu)return nullptr;
    const auto* menu=campaign->menu;return menu->size>=sizeof(*menu) && menu->version==1?menu:nullptr;
}
std::filesystem::path Root(){
    wchar_t path[32768]{};const auto count=GetModuleFileNameW(nullptr,path,32768);
    return count && count<32768?std::filesystem::current_path():std::filesystem::path{};
}
uint64_t ImageOpen(void*,const char* file,const char* name,uint32_t flags,Re3MenuImage* info)noexcept{
    if(!file || !name || !info || info->size<sizeof(*info))return 0;
    RwImage* image=nullptr;
    try{
        const auto root=Root();auto path=std::filesystem::u8path(file);
        if(root.empty() || path.is_absolute() || path.has_root_name())return 0;
        for(const auto& part:path)if(part=="..")return 0;
        if(!(flags&RE3_MENU_ORIGINAL))path=std::filesystem::u8path(Gta2kUpstateFile(file));
        path=std::filesystem::weakly_canonical(root/path);
        const auto relative=gta2k_path::Relative(path,root);if(relative.empty() || relative.is_absolute())return 0;
        for(const auto& part:relative)if(part=="..")return 0;
        if (!std::filesystem::is_regular_file(path)) return 0;
        const auto filename=path.string();auto* stream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,filename.c_str());if(!stream)return 0;
        RwTexDictionary* dictionary=nullptr;
        if(RwStreamFindChunk(stream,rwID_TEXDICTIONARY,nil,nil))dictionary=RwTexDictionaryGtaStreamRead(stream);
        RwStreamClose(stream,nil);if(!dictionary)return 0;
        auto* texture=RwTexDictionaryFindNamedTexture(dictionary,name);
        if(texture && texture->raster && texture->raster->width>0 && texture->raster->height>0 && texture->raster->width<=4096 && texture->raster->height<=4096)image=texture->raster->toImage();
        RwTexDictionaryDestroy(dictionary);if(!image)return 0;
        image->convertTo32();if(!image->pixels || image->stride<image->width*4){RwImageDestroy(image);return 0;}
        const auto handle=++nextHandle;if(!handle){RwImageDestroy(image);return 0;}
        images.emplace(handle,image);*info={sizeof(*info),uint32_t(image->width),uint32_t(image->height),uint32_t(image->stride)};return handle;
    }catch(...){if(image)RwImageDestroy(image);return 0;}
}
uint32_t ImageRead(void*,uint64_t handle,uint8_t* pixels,uint32_t bytes,uint32_t stride)noexcept{
    const auto found=images.find(handle);if(found==images.end() || !pixels)return 0;const auto* image=found->second;
    if(stride<uint32_t(image->width)*4 || uint64_t(stride)*image->height>bytes)return 0;
    for(int y=0;y<image->height;++y)std::memcpy(pixels+size_t(y)*stride,image->pixels+y*image->stride,size_t(image->width)*4);return 1;
}
void ImageClose(void*,uint64_t handle)noexcept{const auto found=images.find(handle);if(found!=images.end()){RwImageDestroy(found->second);images.erase(found);}}
uint64_t TextureCreate(void*,const uint8_t* pixels,uint32_t width,uint32_t height,uint32_t stride)noexcept{
    if(!pixels || width==0 || height==0 || width>4096 || height>4096 || stride<width*4)return 0;
    RwImage* image=nullptr;CSprite2d* sprite=nullptr;RwTexture* pendingTexture=nullptr;
    try{
        image=RwImageCreate(width,height,32);if(!image)return 0;RwImageAllocatePixels(image);
        if(!image->pixels){RwImageDestroy(image);return 0;}
        for(uint32_t y=0;y<height;++y)std::memcpy(image->pixels+y*image->stride,pixels+size_t(y)*stride,width*4);
        int32 w,h,depth,format;RwImageFindRasterFormat(image,rwRASTERTYPETEXTURE,&w,&h,&depth,&format);
        auto* raster=RwRasterCreate(w,h,depth,format);if(!raster){RwImageDestroy(image);return 0;}
        const bool copied=RwRasterSetFromImage(raster,image)!=nullptr;RwImageDestroy(image);image=nullptr;
        if(!copied){RwRasterDestroy(raster);return 0;}
        auto* texture=RwTextureCreate(raster);if(!texture){RwRasterDestroy(raster);return 0;}pendingTexture=texture;
        RwTextureSetFilterMode(texture,rwFILTERLINEAR);RwTextureSetAddressing(texture,rwTEXTUREADDRESSCLAMP);
        sprite=new CSprite2d;sprite->m_pTexture=texture;pendingTexture=nullptr;const auto handle=++nextHandle;
        if(!handle){sprite->Delete();delete sprite;return 0;}textures.emplace(handle,sprite);return handle;
    }catch(...){if(image)RwImageDestroy(image);if(pendingTexture)RwTextureDestroy(pendingTexture);if(sprite){sprite->Delete();delete sprite;}return 0;}
}
void TextureClose(void*,uint64_t handle)noexcept{const auto found=textures.find(handle);if(found!=textures.end()){found->second->Delete();delete found->second;textures.erase(found);}}
CRGBA Colour(const Re3MenuColour& colour){return {colour.r,colour.g,colour.b,colour.a};}
void TextureDraw(void*,uint64_t handle,const Re3MenuQuad* quad)noexcept{
    const auto found=textures.find(handle);if(!quad || found==textures.end())return;
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER,(void*)rwFILTERLINEAR);
    RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS,(void*)rwTEXTUREADDRESSCLAMP);
    found->second->Draw(CRect(quad->left,quad->top,quad->right,quad->bottom),Colour(quad->colour),quad->u0,quad->v0,quad->u1,quad->v0,quad->u0,quad->v1,quad->u1,quad->v1);
}
void Rectangle(void*,const Re3MenuQuad* quad)noexcept{if(quad)CSprite2d::DrawRect(CRect(quad->left,quad->top,quad->right,quad->bottom),Colour(quad->colour));}
void NativeText(void*,const Re3MenuText* text)noexcept{
    if(!text || text->size<sizeof(*text) || !text->text || text->width<=0)return;
    const auto saved=CFont::Details;
    CFont::SetRightJustifyOff();CFont::SetCentreOff();CFont::SetJustifyOff();CFont::SetBackgroundOff();CFont::SetPropOn();CFont::SetSlant(0);
    CFont::SetFontStyle(FONT_LOCALE(FONT_BANK));CFont::SetDropShadowPosition(0);CFont::SetColor(Colour(text->colour));CFont::SetScale(text->scale_x,text->scale_y);
    auto* value=const_cast<wchar*>(reinterpret_cast<const wchar*>(text->text));
#ifdef MORE_LANGUAGES
    const float measured=CFont::IsJapanese()?CFont::GetStringWidth_Jap(value):CFont::GetStringWidth(value,true);
#else
    const float measured=CFont::GetStringWidth(value,true);
#endif
    if(measured>text->width){const float fit=text->width/measured;CFont::SetScale(text->scale_x*fit,text->scale_y*fit);}
    if(text->alignment==1){CFont::SetCentreOn();CFont::SetCentreSize(text->width+1);}
    else if(text->alignment==2)CFont::SetRightJustifyOn();else CFont::SetWrapx(text->x+text->width+1);
    CFont::PrintString(text->x,text->y,value);CFont::DrawFonts();CFont::Details=saved;
}
const uint16_t* Translate(void*,const char* key)noexcept{return key?reinterpret_cast<const uint16_t*>(TheText.Get(key)):nullptr;}
void Triangle(void*,const Re3MenuTriangle* t)noexcept{if(t)CSprite2d::Draw2DPolygon(t->x1,t->y1,t->x2,t->y2,t->x3,t->y3,t->x3,t->y3,Colour(t->colour));}
void Mesh(void*,uint64_t id,const Re3MenuVertex* source,uint32_t count)noexcept{
    if(!source || !count || count>6 || count%3)return;const auto found=textures.find(id);if(id && found==textures.end())return;
    float xy[12]{},uv[12]{};for(uint32_t i=0;i<count;++i){xy[i*2]=source[i].x;xy[i*2+1]=source[i].y;uv[i*2]=source[i].u;uv[i*2+1]=source[i].v;}
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER,(void*)rwFILTERLINEAR);RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS,(void*)rwTEXTUREADDRESSCLAMP);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER,id?found->second->m_pTexture->raster:nil);
    CSprite2d::SetVertices(int(count),xy,uv,Colour(source[0].colour));auto* vertices=CSprite2d::GetVertices();for(uint32_t i=0;i<count;++i){const auto& c=source[i].colour;RwIm2DVertexSetIntRGBA(&vertices[i],c.r,c.g,c.b,c.a);}RwIm2DRenderPrimitive(rwPRIMTYPETRILIST,vertices,int(count));
}
const Re3MenuHost host{sizeof(host),1,nullptr,ImageOpen,ImageRead,ImageClose,TextureCreate,TextureClose,TextureDraw,Rectangle,NativeText,Translate,Triangle,Mesh};
}
void Re3CampaignMenuArtRelease(){
    const auto* menu=Service();
    if(menu && menu->renderer_release)menu->renderer_release(menu->user);
}
const Re3MenuHost* Re3MenuCanvas(){return &host;}
static void DrawPointer(CMenuManager& menu){
    if(!menu.m_bShowMouse)return;
    RwUInt32 zTest=0,zWrite=0,alpha=0,src=0,dst=0;RwRaster* raster=nullptr;
    RwRenderStateGet(rwRENDERSTATEZTESTENABLE,&zTest);RwRenderStateGet(rwRENDERSTATEZWRITEENABLE,&zWrite);RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE,&alpha);RwRenderStateGet(rwRENDERSTATESRCBLEND,&src);RwRenderStateGet(rwRENDERSTATEDESTBLEND,&dst);RwRenderStateGet(rwRENDERSTATETEXTURERASTER,&raster);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)TRUE);RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)rwBLENDSRCALPHA);RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)rwBLENDINVSRCALPHA);
    const float sx=(std::min)(SCREEN_WIDTH/640.f,SCREEN_HEIGHT/480.f),sy=SCREEN_HEIGHT/480.f;const float x=float(menu.m_nMousePosX),y=float(menu.m_nMousePosY);const auto index=menu.field_518==4?MENUSPRITE_MOUSET:MENUSPRITE_MOUSE;
    menu.m_aMenuSprites[index].Draw(CRect(x+10*sx,y+3*sy,x+85*sx,y+78*sy),CRGBA(100,100,100,50));menu.m_aMenuSprites[index].Draw(CRect(x,y,x+75*sx,y+75*sy),CRGBA(255,255,255,255));
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)uintptr_t(zTest));RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)uintptr_t(zWrite));RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)uintptr_t(alpha));RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)uintptr_t(src));RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)uintptr_t(dst));RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);
}
uint64_t Re3MenuCopyRasterImage(RwRaster* raster,Re3MenuImage* info){
    if(!raster || !info || info->size<sizeof(*info))return 0;
    auto* image=raster->toImage();if(!image)return 0;image->convertTo32();
    if(!image->pixels || image->width<=0 || image->height<=0 || image->width>4096 || image->height>4096 || image->stride<image->width*4){RwImageDestroy(image);return 0;}
    try{const auto id=++nextHandle;if(!id){RwImageDestroy(image);return 0;}images.emplace(id,image);*info={sizeof(*info),uint32_t(image->width),uint32_t(image->height),uint32_t(image->stride)};return id;}catch(...){RwImageDestroy(image);return 0;}
}
bool Re3CampaignDrawMenuRoot(CMenuManager& menu){
    const auto* service=Service();if(!service)return false;
    const auto kind=Re3CampaignMenuKind(menu);
    if(kind!=RE3_MENU_MAIN && kind!=RE3_MENU_PAUSE && kind!=RE3_MENU_PROFILES && kind!=RE3_MENU_NAME)return false;
    std::array<Re3MenuRow,NUM_MENUROWS> rows{};uint32_t count=0;
    while(count<rows.size() && aScreens[menu.m_nCurrScreen].m_aEntries[count].m_Action!=MENUACTION_NOTHING){
        const auto* key=aScreens[menu.m_nCurrScreen].m_aEntries[count].m_EntryName;rows[count]={key,reinterpret_cast<const uint16_t*>(TheText.Get(key))};++count;
    }
    const Re3MenuFrame frame{sizeof(frame),menu.GetIsMenuActive()?1u:0u,uint32_t(kind),CTimer::GetTimeInMillisecondsPauseMode(),menu.m_PrefsLanguage==CMenuManager::LANGUAGE_AMERICAN?1u:0u,
        float(SCREEN_WIDTH),float(SCREEN_HEIGHT),float(menu.m_nMousePosX),float(menu.m_nMousePosY),float(menu.m_nMouseOldPosX),float(menu.m_nMouseOldPosY),menu.m_nCurrOption,count,rows.data()};
    RwUInt32 zTest=0,zWrite=0,alpha=0;RwRenderStateGet(rwRENDERSTATEZTESTENABLE,&zTest);RwRenderStateGet(rwRENDERSTATEZWRITEENABLE,&zWrite);RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE,&alpha);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)TRUE);
    Re3MenuResult result{sizeof(result)};const bool drawn=service->draw_root(service->user,&host,&frame,&result)!=0 && result.handled;
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)uintptr_t(zTest));RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)uintptr_t(zWrite));RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)uintptr_t(alpha));
    if(!drawn)return false;
    if(result.selected>=0 && uint32_t(result.selected)<count)menu.m_nCurrOption=result.selected;
    menu.m_nHoverOption=result.mouse_hover?HOVEROPTION_RANDOM_ITEM:HOVEROPTION_NOT_HOVERING;
    if(result.mouse_hover && result.hover_row>=0 && uint32_t(result.hover_row)<count)menu.m_nOptionMouseHovering=result.hover_row;
    if(result.show_mouse)menu.m_bShowMouse=true;Re3MenuNavigationDraw(menu,frame);DrawPointer(menu);return true;
}
