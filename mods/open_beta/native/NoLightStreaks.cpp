#include "RncPlugin.h"

// Suppress existing trails as well as newly registered ones.
RNC_EXPORT int TrailCount(int) { return 0; }
