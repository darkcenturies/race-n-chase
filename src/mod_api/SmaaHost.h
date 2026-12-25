#pragma once
#include <cstdint>
void Re3SmaaRender(bool hud=false);
void Re3SmaaRelease();
int Re3SmaaSetting(unsigned id);
bool Re3SmaaSetSetting(unsigned id,int value);

void Re3SmaaSceneBegin();
void Re3SmaaSceneEnd();
bool Re3SmaaCutsceneBlurEnabled();

class CEntity;
struct Re3SmaaVehicleScope {bool previous;explicit Re3SmaaVehicleScope(CEntity*);~Re3SmaaVehicleScope();};
bool Re3SmaaCutsceneInkEnabled();
void Re3SmaaBloodDraw(bool enabled);

extern std::int8_t Re3CutsceneBlur;
extern std::int8_t Re3CutsceneStopMotion;
