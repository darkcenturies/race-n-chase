#pragma once
struct CRegisteredCorona;
bool Gta2kCoronaFlareVisible(const CRegisteredCorona& corona);
#ifdef GTA2K_SOURCE_TESTING
extern unsigned Gta2kCoronaProbeId, Gta2kCoronaProbeCalls, Gta2kCoronaProbeDraws;
extern bool Gta2kCoronaProbeClear, Gta2kCoronaProbeOnScreen;
extern bool Gta2kCoronaProbeCloudBlock;
#endif
