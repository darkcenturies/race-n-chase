#pragma once
// Resolve a missing relative game read against the cache, then DataPath
// in race-n-chase.ini. Writes stay beside the executable.
#include <stdio.h>
const char* Re3GameDataPath(const char* filename, bool readOnly);
FILE* Re3Fopen(const char* filename, const char* mode);
FILE* Re3Fcaseopen(const char* filename, const char* mode);
const char* Re3UserFilesFolder();
const char* Re3ControlIniPath();
void Re3LoadControlSettings();
void Re3SaveCutsceneSettings();
