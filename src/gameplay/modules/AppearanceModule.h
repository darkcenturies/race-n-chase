#pragma once
#include "../mod_api/AppearanceService.h"
#include <filesystem>
using CampaignAppearanceResolve=const char*(*)(void*,const char*);
void CampaignAppearanceStart(const std::filesystem::path&,CampaignAppearanceResolve=nullptr,void* context=nullptr);
const Re3AppearanceService* CampaignAppearanceApi();
