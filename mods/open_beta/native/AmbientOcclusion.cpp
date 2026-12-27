#include "RncPlugin.h"
using DWORD = unsigned long;
#include "OcclusionCode.inc"
RNC_EXPORT const DWORD* Shader(bool resolve) { return resolve ? resolveCode : occlusionCode; }
