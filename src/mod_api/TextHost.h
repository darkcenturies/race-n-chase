#pragma once
#include <stdint.h>
const uint16_t* Re3ModLoaderText(const char* key);

const uint16_t* Re3ModTextFallback(const char* key,const uint16_t* original,const uint16_t* missing);
