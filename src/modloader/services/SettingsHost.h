#pragma once
#include "SettingsService.h"
#include "MenuService.h"
class CMenuManager;
void Re3SettingsPrepare();
bool Re3ModListInput(CMenuManager&);
bool Re3SettingsScrollInput(CMenuManager&);
int Re3SettingsVisibleRows(int fallback);
int Re3SettingsVisibleRowsFor(int screen,int fallback);
float Re3SettingsRowStep(float fallback);
bool Re3SettingsPageActive();
void Re3SettingsRowText(CMenuManager&,int,unsigned short*&,unsigned short*&,bool&);
bool Re3SettingsModRowOff(CMenuManager&,int);
void Re3SettingsHelp(const Re3MenuFrame&,const Re3MenuHost*);
const uint16_t* Re3SettingsPageTitle();
void Re3SettingsNativeDefaults();
float Re3SettingsBrightness(float);

float Re3SettingsTrack(float fallback,unsigned member);
