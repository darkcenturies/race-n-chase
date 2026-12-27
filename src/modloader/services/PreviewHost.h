#pragma once
#include "common.h"
#include "AppearanceService.h"
Re3PreviewBounds Re3PreviewBoundsFor(RpClump*);
void Re3PreviewSetGaze(RpClump*,float pitch);
bool Re3PreviewStart(RpClump*);
void Re3PreviewUpdate(RpClump*,float seconds);
void Re3PreviewStop(RpClump*);
RwV3d Re3PreviewPosition(RpClump*,float windowX,float windowY);
void Re3PreviewRender(RpClump*);
