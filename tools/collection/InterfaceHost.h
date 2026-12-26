#pragma once
#include "InterfaceService.h"
#include "Re3ModApi.h"
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;

namespace InterfaceHost {
static const void* service(const char* name){
    const auto* api=Re3GetModApi(RE3_MOD_API_VERSION);
    return api && api->service?api->service(name,1):nullptr;
}
static CRGBA colour(uint32_t v){return CRGBA(v>>24,(v>>16)&255,(v>>8)&255,v&255);}
static float scale(){return SCREEN_HEIGHT/480.f;}
static void fill(float l,float t,float r,float b,uint32_t a,uint32_t z){
    float s=scale();
    CSprite2d::SetVertices(CRect(l*s,t*s,r*s,b*s),colour(z),colour(z),colour(a),colour(a),false);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER,nil);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)FALSE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)FALSE);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)TRUE);
    RwIm2DRenderPrimitive(rwPRIMTYPETRIFAN,CSprite2d::GetVertices(),4);
}
static void quad(const float* v,uint32_t c){
    float s=scale();
    CSprite2d::Draw2DPolygon(v[0]*s,v[1]*s,v[2]*s,v[3]*s,v[6]*s,v[7]*s,v[4]*s,v[5]*s,colour(c));
}
static void print(const char* label,float x,float y,float size,float limit,uint32_t c,int face,int align){
    if(!label || strlen(label)>=96)return;
    float s=scale();wchar value[96];AsciiToUnicode(label,value);
    CFont::SetJustifyOff();CFont::SetBackgroundOff();CFont::SetCentreOff();CFont::SetRightJustifyOff();
    CFont::SetPropOn();CFont::SetWrapx(SCREEN_WIDTH);CFont::SetRightJustifyWrap(0);
    CFont::SetCentreSize(SCREEN_WIDTH);
    CFont::SetFontStyle(face?FONT_HEADING:FONT_BANK);
    float sx=size*s*(face?.78f:.82f);
    CFont::SetScale(sx,size*s);
    const float w=CFont::GetStringWidth(value,true);
    if(w>limit*s)CFont::SetScale(sx*limit*s/w,size*s);
    if(align==1)CFont::SetCentreOn();
    if(align==2)CFont::SetRightJustifyOn();
    CFont::SetDropShadowPosition(0);
    CFont::SetColor(colour(c));CFont::PrintString(s*x,s*y,value);
}
static void icon(void* ptr,float x,float y,float width){
    float s=scale();
    if(ptr)static_cast<CSprite2d*>(ptr)->Draw(CRect(x*s,y*s,(x+width)*s,(y+width)*s),CRGBA(255,249,230,255));
}
static InterfaceCanvas canvas(CSprite2d* sprite=nullptr){
    return {SCREEN_WIDTH/scale(),fill,quad,print,sprite,icon};
}
}
