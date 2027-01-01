#pragma once
#ifdef RNC_CORE_TRACE
void RncCoreHit(unsigned subsystem);
#else
inline void RncCoreHit(unsigned) {}
#endif
