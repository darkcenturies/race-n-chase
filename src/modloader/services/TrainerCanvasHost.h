#pragma once
#include "TrainerService.h"
uint64_t Re3TrainerTexture(void*,const uint8_t*,uint32_t,uint32_t,uint32_t);
void Re3TrainerTextureRelease(void*,uint64_t);
uint64_t Re3TrainerIcon(void*,uint32_t);
void Re3TrainerTriangles(void*,uint64_t,const Re3TrainerVertex*,uint32_t);
void Re3TrainerCanvasRelease();
