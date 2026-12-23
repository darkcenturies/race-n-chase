#pragma once
#include "Re3ModApi.h"
void Re3ModHostStart();
void Re3ModHostStop();
void Re3ModHostEvent(uint32_t event);
bool Re3ModHostCheckRequired(const wchar_t* manifest);
bool Re3ModHostValidateRequired();
