#pragma once
#include "../mod_api/DarkelService.h"
#include <filesystem>
void CampaignDarkelStart(const std::filesystem::path& root);
void CampaignDarkelReset();
const Re3DarkelService* CampaignDarkelApi();
