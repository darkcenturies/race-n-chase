#pragma once
#include "FontService.h"
#include <array>
void Re3InitialiseCampaignFonts(int16_t (*widths)[193]);
void Re3ReleaseCampaignFonts(int16_t (*widths)[193]);
bool Re3DrawCampaignGlyph(float,float,uint16_t);
void Re3ScaleCampaignFont(float&,float&);
int16_t Re3CampaignFontStyle(int16_t);
struct Re3FontScope {
 std::array<int16_t,579> saved{};uint32_t previous=0;bool active=false;
 explicit Re3FontScope(uint32_t scope);
 ~Re3FontScope();
 Re3FontScope(const Re3FontScope&)=delete;
 Re3FontScope& operator=(const Re3FontScope&)=delete;
};
struct Re3FontLineFit {
 float x,y;bool changed=false;
 Re3FontLineFit(float,const uint16_t*);
 ~Re3FontLineFit();
};
