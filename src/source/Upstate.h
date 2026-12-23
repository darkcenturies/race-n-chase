#pragma once
#include <string>
#include <cstdint>
// One GTA 2000 campaign; validate required content before engine startup.
void Gta2kValidateGame();
bool Gta2kGta3dEnabled();
bool Gta2kGta3dCampaignEnabled();
bool Gta2kWorldEnabled();
const char* Gta2kWorldName();
const char* Gta2kWorldDat();
const char* Gta2kWorldCullCache();
const char* Gta2kWorldMap();
int Gta2kUpstateLimit(int stock, int upstate);
const std::uint32_t& Gta2kUpstateSaveBytes();
std::string Gta2kUpstateFile(const char* file);
const char* Gta2kUpstateSaveDirectory();
void Gta2kUpstateResetTraits();
void Gta2kUpstateMatchModel(const char* name, int id);
bool Gta2kUpstateModelTrait(int category, int id);
unsigned short* Gta2kUpstateText(const char* key);
