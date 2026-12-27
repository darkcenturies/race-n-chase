#include "common.h"
#include "CollectionFeatures.h"
#include "FontHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "MenuHost.h"
#include "Font.h"
#include "Sprite2d.h"
#include "TxdStore.h"
#include "RwHelper.h"
#include "Timer.h"
#include "main.h"
#include <algorithm>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
uint64_t Re3MenuCopyRasterImage(RwRaster*,Re3MenuImage*);
namespace {
uint32_t scope=RE3_FONT_DEFAULT;
std::array<int16_t,579> original{};
bool remembered=false;
const Re3FontService* Service(){
 if (!CollectionFeatures::GtaFonts()) return nullptr;
const auto* api=Re3GetModApi(1);if(!api)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(api->service("gta2k-campaign",1));if(!c || c->size<RE3_CAMPAIGN_BYTES_THROUGH(fonts) || !c->fonts)return nullptr;return c->fonts->size>=sizeof(Re3FontService) && c->fonts->version==1?c->fonts:nullptr;}
uint64_t Image(void*,uint32_t kind,Re3MenuImage* info){
 RwTexture* texture=nullptr;if(kind<=RE3_FONT_HEADING)texture=CFont::Sprite[kind].m_pTexture;else if(kind==RE3_FONT_REFERENCE){const auto slot=CTxdStore::FindTxdSlot("fonts");auto* store=slot>=0?CTxdStore::GetSlot(slot):nullptr;if(store && store->texDict)texture=RwTexDictionaryFindNamedTexture(store->texDict,"font3");}return texture?Re3MenuCopyRasterImage(texture->raster,info):0;
}
Re3FontHost Host(){return {sizeof(Re3FontHost),1,nullptr,Re3MenuCanvas(),Image};}
Re3MenuColour Colour(CRGBA c){return {c.r,c.g,c.b,c.a};}
bool Latin(){
 return CFont::ModIsLatin();
}
struct State {
 static constexpr int states[]={rw::TEXTUREFILTER,rw::TEXTUREADDRESSU,rw::TEXTUREADDRESSV,rw::ALPHATESTFUNC,rw::ALPHATESTREF,rw::ZTESTENABLE,rw::ZWRITEENABLE,rw::VERTEXALPHA,rw::SRCBLEND,rw::DESTBLEND};
 std::array<rw::uint32,sizeof(states)/sizeof(states[0])> saved{};RwRaster* raster=nullptr;
 State(){for(size_t i=0;i<saved.size();++i)saved[i]=rw::GetRenderState(states[i]);RwRenderStateGet(rwRENDERSTATETEXTURERASTER,&raster);rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAALWAYS);rw::SetRenderState(rw::ALPHATESTREF,0);rw::SetRenderState(rw::ZTESTENABLE,FALSE);rw::SetRenderState(rw::ZWRITEENABLE,FALSE);rw::SetRenderState(rw::VERTEXALPHA,TRUE);rw::SetRenderState(rw::SRCBLEND,rw::BLENDSRCALPHA);rw::SetRenderState(rw::DESTBLEND,rw::BLENDINVSRCALPHA);}
 ~State(){for(size_t i=0;i<saved.size();++i)rw::SetRenderState(states[i],saved[i]);RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);}
};
}
void Re3InitialiseCampaignFonts(int16_t (*widths)[193]){if(!widths)return;if(!remembered){std::copy_n(&widths[0][0],579,original.begin());remembered=true;}const auto* service=Service();if(!service){std::copy(original.begin(),original.end(),&widths[0][0]);return;}std::array<int16_t,579> copy=original;const auto host=Host();if(service->initialise(service->user,&host,copy.data(),uint32_t(copy.size())))std::copy(copy.begin(),copy.end(),&widths[0][0]);}
void Re3ReleaseCampaignFonts(int16_t (*widths)[193]){if(widths && remembered)std::copy(original.begin(),original.end(),&widths[0][0]);scope=RE3_FONT_DEFAULT;const auto* s=Service();if(s)s->renderer_release(s->user);}
Re3FontScope::Re3FontScope(uint32_t kind){const auto* service=Service();if(!service || !Latin() || !CFont::ModMetrics(saved.data(),false))return;const auto host=Host();if(!service->metrics(service->user,&host,kind,saved.data(),uint32_t(saved.size())))return;CFont::DrawFonts();previous=scope;active=CFont::ModMetrics(saved.data(),true);if(active)scope=kind;}
Re3FontScope::~Re3FontScope(){if(active){CFont::DrawFonts();CFont::ModMetrics(saved.data(),true);scope=previous;}}
bool Re3DrawCampaignGlyph(float x,float y,uint16_t glyph){const auto* service=Service();if(!service || !Latin())return false;const auto& d=CFont::Details;const Re3FontGlyph input{sizeof(input),scope,uint32_t(d.style),glyph,CTimer::GetTimeInMillisecondsPauseMode(),x,y,d.scaleX,d.scaleY,float(SCREEN_WIDTH),float(SCREEN_HEIGHT),SCREEN_SCALE_X(d.dropShadowPosition),SCREEN_SCALE_Y(d.dropShadowPosition),Colour(d.color),Colour(d.dropColor)};const auto host=Host();State state;return service->glyph(service->user,&host,&input)!=0;}
void Re3ScaleCampaignFont(float& x,float& y){const auto* service=Service();if(service)service->scale(service->user,scope,&x,&y);}
int16_t Re3CampaignFontStyle(int16_t style){const auto* service=Service();return service && Latin()?int16_t(service->select_style(service->user,scope,style)):style;}
Re3FontLineFit::Re3FontLineFit(float left,const uint16_t* text):x(CFont::Details.scaleX),y(CFont::Details.scaleY){
 if(scope!=RE3_FONT_DEFAULT && scope!=RE3_FONT_HUD && scope!=RE3_FONT_NOTICE && scope!=RE3_FONT_NUMERIC && scope!=RE3_FONT_HELP)return;if(!text || !Latin())return;const auto& d=CFont::Details;const float width=d.centre?d.centreSize:d.rightJustify?left-d.rightJustifyWrap:d.wrapX-left;if(width<=0)return;float longest=0;for(auto* p=text;*p;){longest=std::max(longest,CFont::GetStringWidth(const_cast<wchar*>(p)));while(*p && *p!=' ')++p;while(*p==' ')++p;}if(longest>width){const float fit=width/longest*.99f;CFont::SetScale(x*fit,y*fit);changed=true;}
}
Re3FontLineFit::~Re3FontLineFit(){if(changed){CFont::Details.scaleX=x;CFont::Details.scaleY=y;}}
