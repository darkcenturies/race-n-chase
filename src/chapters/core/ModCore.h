#pragma once
#include "../../unified/RncWorldState.h"

#ifdef __cplusplus
#include <filesystem>
#include <string>
namespace rnc::chapters {
// Engine thread only. An empty selection never reads a profile or loads code.
// Returns whether any lifecycle plugins started. Invalid selections throw.
bool startMods(const std::filesystem::path& install, uint32_t chapter,
               const std::filesystem::path& data, const std::filesystem::path& user,
               const std::wstring& profile);
}

extern "C" {
#endif

// No C++ ownership crosses the native compiler boundary. A world snapshot is
// copied immediately. The simulation dispatches one callback per completed step.
void RncModWorld(const RncWorldState* snapshot);
void RncModTick(void);
void RncModStop(void);

#ifdef __cplusplus
}
#endif
