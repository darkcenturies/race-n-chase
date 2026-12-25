#include "GameDataPath.h"
#include "SmaaHost.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
char gDataPath[MAX_PATH]{};
char gCachePath[MAX_PATH]{};
char gUserFiles[MAX_PATH]{};
bool gLoaded = false;

std::string ExeDirectory()
{
	char exe[MAX_PATH]{};
	GetModuleFileNameA(nullptr, exe, MAX_PATH);
	std::string path(exe);
	const auto slash = path.find_last_of("\\/");
	return slash == std::string::npos ? std::string(".") : path.substr(0, slash);
}

std::string ControlPath()
{
	return ExeDirectory() + "\\race-n-chase.ini";
}

bool Absolute(const char* filename)
{
	return filename && filename[0] && (filename[1] == ':' || filename[0] == '\\' || filename[0] == '/');
}

bool Exists(const char* path)
{
	return path && path[0] && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

void Load()
{
	if (gLoaded) return;
	gLoaded = true;
	const std::string ini = ControlPath();
	GetPrivateProfileStringA("Game", "DataPath", "", gDataPath, MAX_PATH, ini.c_str());
	Re3CutsceneBlur = GetPrivateProfileIntA("Cutscenes", "Blur", 1, ini.c_str()) ? 1 : 0;
	Re3CutsceneStopMotion = GetPrivateProfileIntA("Cutscenes", "StopMotion", 0, ini.c_str()) ? 1 : 0;
	const char* cache = std::getenv("GTA_COLLECTION_CACHE");
	if (cache && cache[0])
		strncpy(gCachePath, cache, MAX_PATH - 1);
	const char* configured = std::getenv("GTA_COLLECTION_USERFILES");
	if (configured && configured[0])
		strncpy(gUserFiles, configured, MAX_PATH - 1);
	else
		strncpy(gUserFiles, (ExeDirectory() + "\\userfiles").c_str(), MAX_PATH - 1);
	CreateDirectoryA(gUserFiles, nullptr);
}

const char* Prefer(const char* filename, char* resolved)
{
	if (Exists(filename))
		return filename;
	if (gCachePath[0]) {
		std::snprintf(resolved, MAX_PATH, "%s\\%s", gCachePath, filename);
		if (Exists(resolved))
			return resolved;
	}
	if (gDataPath[0]) {
		std::snprintf(resolved, MAX_PATH, "%s\\%s", gDataPath, filename);
		if (Exists(resolved))
			return resolved;
	}
	return filename;
}
}

void Re3LoadControlSettings()
{
	Load();
}

const char* Re3ControlIniPath()
{
	Load();
	static char path[MAX_PATH]{};
	strncpy(path, ControlPath().c_str(), MAX_PATH - 1);
	return path;
}

const char* Re3UserFilesFolder()
{
	Load();
	return gUserFiles;
}

void Re3SaveCutsceneSettings()
{
	Load();
	const std::string ini = ControlPath();
	WritePrivateProfileStringA("Cutscenes", "Blur", Re3CutsceneBlur ? "1" : "0", ini.c_str());
	WritePrivateProfileStringA("Cutscenes", "StopMotion", Re3CutsceneStopMotion ? "1" : "0", ini.c_str());
}

const char* Re3GameDataPath(const char* filename, bool readOnly)
{
	Load();
	if (!readOnly || !filename || !filename[0] || Absolute(filename))
		return filename;
	thread_local char resolved[MAX_PATH]{};
	return Prefer(filename, resolved);
}
