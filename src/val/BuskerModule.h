#pragma once
#include "../mod_api/BuskerService.h"
#include <filesystem>
void CampaignBuskerStart(const std::filesystem::path&, bool sharedMod = false, bool beta = false);
const Re3BuskerService* CampaignBuskerApi();
