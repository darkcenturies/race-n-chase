#pragma once
#include "common.h"
#include <string>
#include "CharacterService.h"
const Re3CharacterResourceHost* Re3CharacterResources();
RpClump* Re3CharacterCloneCutscene(RpClump*,const char*);
void Re3CharacterModelTextures(RpClump*,const char*);
void Re3CharacterHeadBindPose(RpClump*);
void Re3CharacterEmbeddedHead(RpClump*,bool);
std::string Re3CharacterAnimation(const char*);
class Re3CharacterCloneScope {
    bool previousBody,previousHead;
public:
    explicit Re3CharacterCloneScope(bool head=false);
    ~Re3CharacterCloneScope();
};
