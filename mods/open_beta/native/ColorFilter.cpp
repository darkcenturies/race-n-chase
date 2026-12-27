#include "RncPlugin.h"
using BYTE = unsigned char;
#include "BetaGrade.inc"
RNC_EXPORT const BYTE* Shader(bool cloud) { return cloud ? cloudCode : e3Code; }
