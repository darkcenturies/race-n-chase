#pragma once
#include "DarkelSceneService.h"
#include <string>
class CEntity;
const Re3DarkelSceneHost* Re3DarkelSceneNative();
uint32_t Re3DarkelSceneAvailable(void*,int32_t);
uint32_t Re3DarkelSceneStart(void*,int32_t,const Re3DarkelPoint*);
uint32_t Re3DarkelSceneState(void*);
void Re3DarkelSceneStop(void* = nullptr);
bool Re3DarkelCutsceneActive();
std::string Re3DarkelCutsceneFile(const char*);
void Re3DarkelCutsceneAudio();
void Re3DarkelCutsceneDraw();
void Re3DarkelCutscenePose(CEntity*);
void Re3DarkelCutsceneRestorePose(CEntity*);
void Re3DarkelCanePose(CEntity*);
void Re3DarkelCaneRender(CEntity*);
