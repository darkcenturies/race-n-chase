#pragma once
#include <cstdint>
class CEntity;
struct Gta2kShadowCasterScope {bool previous;explicit Gta2kShadowCasterScope(CEntity*);~Gta2kShadowCasterScope();};
struct Gta2kShadowTextureScope {bool active;std::uint32_t previous[6]{};explicit Gta2kShadowTextureScope(const void*);~Gta2kShadowTextureScope();};
bool Gta2kStoreDynamicShadow(CEntity*,bool pedestrian);
void Gta2kDynamicShadowsShutdown();
int Gta2kShadowQueueLimit(int capacity);
int Re3ShadowMode();
unsigned Re3ShadowBudget();
bool Re3ShadowSetMode(int);
bool Re3ShadowSetBudget(float);
