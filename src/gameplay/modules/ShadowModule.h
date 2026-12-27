#pragma once
#include "../mod_api/ShadowService.h"
#include <filesystem>
void CampaignShadowStart(const std::filesystem::path& root);
const Re3ShadowService* CampaignShadowApi();
