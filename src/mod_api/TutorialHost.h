#pragma once
#include "TutorialService.h"
const Re3TutorialHost* Re3TutorialNative();
bool Re3TutorialStart(int kind,bool nativeLauncher=false);
void Re3TutorialUpdate();
void Re3TutorialReset();
bool Re3RampagePreviewStart();
void Re3RampagePreviewDraw();

class CRunningScript;
void Re3TutorialThread(CRunningScript*);
