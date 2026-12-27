#pragma once
#include "MenuService.h"
class CMenuManager;
class CRGBA;
bool Re3CampaignMenuLayout(Re3MenuLayout&);
bool Re3CampaignMenuLayoutActive();
float Re3CampaignMenuX(float);
float Re3CampaignMenuSizeX(float);
float Re3CampaignMenuY(float);
bool Re3CampaignMenuBackground(CMenuManager&);
void Re3CampaignMenuFrame(CMenuManager&);
bool Re3CampaignMenuItem(CMenuManager&,int,const unsigned short*,const unsigned short*,float,bool,bool);
float Re3CampaignMenuMessage(CMenuManager&,const unsigned short*);
bool Re3CampaignMenuSlider(float,float,float,float,float,float,float&);
bool Re3CampaignMenuSliderHover(CMenuManager&,float,float,int,int,int,bool);
CRGBA Re3CampaignMenuColour(unsigned,const CRGBA&);
