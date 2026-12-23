#pragma once
#include "AppearanceModule.h"
void CampaignPreviewStart(const std::filesystem::path&,CampaignAppearanceResolve,void*);
uint32_t CampaignPreviewAnimation(void*,const Re3PreviewAnimationHost*);
float CampaignPreviewStep(void*,float,float,float);
uint32_t CampaignPreviewPlace(void*,const Re3PreviewView*,Re3CharacterVector*);
uint32_t CampaignPreviewHead(void*,const Re3CharacterMatrix*,const Re3CharacterMatrix*,Re3CharacterMatrix*,Re3CharacterPose*);
