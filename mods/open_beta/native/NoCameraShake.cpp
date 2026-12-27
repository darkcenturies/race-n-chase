#include "RncPlugin.h"

// Suppress only the final translation. Leave camera control and timers intact.
RNC_EXPORT float CameraOffset(float) { return 0.f; }
