#pragma once
#include <cstdint>
extern std::int8_t Gta2kTimecycle;
bool Gta2kTimecycleReady();
bool Gta2kTimecycleReloading();
bool Gta2kLoadTimecycle(unsigned char* buffer,int capacity);
void Gta2kTimecycleChanged(signed char before,signed char after);
#ifdef GTA2K_SOURCE_TESTING
extern bool Gta2kTimecycleProbeReject;
#endif
