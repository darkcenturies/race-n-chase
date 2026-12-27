#pragma once
#include "TripSkipService.h"
const Re3TripSkipService* Re3TripSkipApi();
const Re3TripHost* Re3TripSkipNative();
void Re3TripSkipUpdate();
void Re3TripSkipReset();
void Re3TripSkipDraw();
bool Re3TripSkipRequest(bool mission);
const char* Re3TripSkipStatus();
