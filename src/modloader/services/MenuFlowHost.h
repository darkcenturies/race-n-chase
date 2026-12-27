#pragma once
#include <cstdint>
class CMenuManager;
void Re3PrepareCampaignMenu(CMenuManager&);
bool Re3CampaignMenuInput(CMenuManager&);
const std::uint16_t* Re3CampaignMenuCaption(const char*);
std::uint32_t Re3CampaignMenuKind(const CMenuManager&);

const std::uint16_t* Re3CampaignTextFallback(const char*);
