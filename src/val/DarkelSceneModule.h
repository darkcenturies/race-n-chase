#pragma once
#include "../mod_api/DarkelSceneService.h"
#include <filesystem>
void CampaignDarkelSceneStart(const std::filesystem::path&);
const Re3DarkelSceneService* CampaignDarkelSceneApi();
