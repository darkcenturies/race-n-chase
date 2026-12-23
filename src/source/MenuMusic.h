#pragma once
#include <cstdint>
bool Gta2kServiceMenuMusic(bool eligible, bool radioPreview);
bool Gta2kMenuMusicOwnsStream();
void Gta2kMenuMusicStreamClosed();
void Gta2kServiceLoadingMusic();
#ifdef GTA2K_SOURCE_TESTING
bool Gta2kMenuMusicProbe();
#endif

void Gta2kMenuMusicChanged(std::int8_t oldValue,std::int8_t newValue);
