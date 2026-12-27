#pragma once
#include <stdint.h>
void Re3DialogueNote(const char* key,const uint16_t* text,uint32_t duration);
void Re3DialogueTick();
bool Re3DialogueDraw(const uint16_t* text);
void Re3DialogueReset();
void Re3DialogueRelease();

void Re3DialogueAudioLoad(const char* name);
void Re3DialogueAudioPlay();
void Re3DialogueOverlay();
class CPed;
class CVehicle;
void Re3DialogueCarjack(CPed* victim,CVehicle* vehicle);
class CCutsceneObject;
class CCam;
void Re3DialoguePhoneActor(CCutsceneObject*,int model);
void Re3DialoguePhoneClear();
bool Re3DialoguePhoneCamera(CCam*);

bool Re3DialoguePhoneScene();

void Re3DialoguePhoneRender(CCutsceneObject*);

class CRunningScript;
uint32_t Re3DialogueScriptReply(const char* event);
bool Re3DialogueBeforeAudio(CRunningScript*,const char* name);
bool Re3DialogueAudioFinished(bool);
void Re3DialogueIntroState(bool playing);
bool Re3DialogueBigMessage(const char* key,uint32_t duration,uint16_t style);
bool Re3DialogueBeforePlay(CRunningScript*);
