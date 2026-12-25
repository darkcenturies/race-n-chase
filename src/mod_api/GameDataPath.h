#pragma once
// Resolve a missing relative game read against the cache, then DataPath
// in race-n-chase.ini. Writes stay beside the executable.
const char* Re3GameDataPath(const char* filename, bool readOnly);
const char* Re3UserFilesFolder();
const char* Re3ControlIniPath();
void Re3LoadControlSettings();
void Re3SaveCutsceneSettings();
