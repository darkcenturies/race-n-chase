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
char gGameRoot[MAX_PATH]{};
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
	if (!path || !path[0]) return false;
	const DWORD attributes = GetFileAttributesA(path);
	// Empty Classic folders such as audio and models exist beside the player.
	// A directory is not a readable game file, so DataPath still has to supply it.
	return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

void TrimSlash(char* path)
{
	const size_t length = path ? strlen(path) : 0;
	if (length && (path[length - 1] == '\\' || path[length - 1] == '/'))
		path[length - 1] = 0;
}

bool Prefix(const char* path, const char* root)
{
	if (!path || !root || !root[0]) return false;
	const size_t length = strlen(root);
	if (_strnicmp(path, root, length) != 0) return false;
	return path[length] == 0 || path[length] == '\\' || path[length] == '/';
}

void NormalizeSlash(char* path)
{
	if (!path) return;
	for (; *path; ++path)
		if (*path == '/')
			*path = '\\';
}

bool Qualified(const char* filename)
{
	return filename && (strchr(filename, '\\') || strchr(filename, '/'));
}

void Join(char* out, const char* left, const char* right)
{
	if (!right || !right[0]) {
		strncpy(out, left, MAX_PATH - 1);
		out[MAX_PATH - 1] = 0;
		NormalizeSlash(out);
		return;
	}
	if (!left || !left[0]) {
		strncpy(out, right, MAX_PATH - 1);
		out[MAX_PATH - 1] = 0;
		NormalizeSlash(out);
		return;
	}
	std::snprintf(out, MAX_PATH, "%s\\%s", left, right);
	NormalizeSlash(out);
}

void RelativeFromRoot(const char* filename, char* relative)
{
	relative[0] = 0;
	if (!filename || !filename[0]) return;

	char cwd[MAX_PATH]{};
	GetCurrentDirectoryA(MAX_PATH, cwd);
	TrimSlash(cwd);

	const char* tail = filename;
	char combined[MAX_PATH]{};
	if (Absolute(filename)) {
		if (gGameRoot[0] && Prefix(filename, gGameRoot))
			tail = filename + strlen(gGameRoot);
		else if (gCachePath[0] && Prefix(filename, gCachePath))
			tail = filename + strlen(gCachePath);
		else {
			strncpy(relative, filename, MAX_PATH - 1);
			relative[MAX_PATH - 1] = 0;
			return;
		}
		while (*tail == '\\' || *tail == '/') ++tail;
		strncpy(relative, tail, MAX_PATH - 1);
		relative[MAX_PATH - 1] = 0;
		return;
	}

	// Names such as MODELS/PARTICLE.TXD are already relative to the game root.
	// SetDir leaves the process in models, txd, data and the other folders, so
	// prepending that folder would look for models\MODELS\PARTICLE.TXD.
	if (!Qualified(filename) && gGameRoot[0] && Prefix(cwd, gGameRoot)) {
		const char* folder = cwd + strlen(gGameRoot);
		while (*folder == '\\' || *folder == '/') ++folder;
		if (*folder)
			Join(combined, folder, filename);
		else
			strncpy(combined, filename, MAX_PATH - 1);
	} else {
		strncpy(combined, filename, MAX_PATH - 1);
	}
	combined[MAX_PATH - 1] = 0;
	NormalizeSlash(combined);
	strncpy(relative, combined, MAX_PATH - 1);
	relative[MAX_PATH - 1] = 0;
}

void Refresh()
{
	gLoaded = true;
	GetCurrentDirectoryA(MAX_PATH, gGameRoot);
	TrimSlash(gGameRoot);
	const std::string ini = ControlPath();
	// The launcher validates this path, including isolated --test imports.
	const char* original = std::getenv("GTA_COLLECTION_ORIGINAL");
	if (original && *original && strlen(original) < MAX_PATH)
		strcpy(gDataPath, original);
	else
		GetPrivateProfileStringA("Game", "DataPath", "", gDataPath, MAX_PATH, ini.c_str());
	TrimSlash(gDataPath);
	Re3CutsceneBlur = GetPrivateProfileIntA("Cutscenes", "Blur", 1, ini.c_str()) ? 1 : 0;
	Re3CutsceneStopMotion = GetPrivateProfileIntA("Cutscenes", "StopMotion", 0, ini.c_str()) ? 1 : 0;
	gCachePath[0] = 0;
	const char* cache = std::getenv("GTA_COLLECTION_CACHE");
	if (cache && cache[0]) {
		strncpy(gCachePath, cache, MAX_PATH - 1);
		TrimSlash(gCachePath);
	}
	const char* configured = std::getenv("GTA_COLLECTION_USERFILES");
	if (configured && configured[0])
		strncpy(gUserFiles, configured, MAX_PATH - 1);
	else
		strncpy(gUserFiles, (ExeDirectory() + "\\userfiles").c_str(), MAX_PATH - 1);
	CreateDirectoryA(gUserFiles, nullptr);
}

void Load()
{
	if (gLoaded) return;
	Refresh();
}

const char* Prefer(const char* filename, char* resolved)
{
	if (Exists(filename))
		return filename;

	char relative[MAX_PATH]{};
	RelativeFromRoot(filename, relative);
	if (!relative[0] || Absolute(relative))
		return filename;

	if (gGameRoot[0]) {
		Join(resolved, gGameRoot, relative);
		if (Exists(resolved))
			return resolved;
	}
	if (gCachePath[0]) {
		Join(resolved, gCachePath, relative);
		if (Exists(resolved))
			return resolved;
	}
	if (gDataPath[0]) {
		Join(resolved, gDataPath, relative);
		if (Exists(resolved))
			return resolved;
		if (Qualified(filename) && !Absolute(filename)) {
			Join(resolved, gDataPath, filename);
			if (Exists(resolved))
				return resolved;
		}
		if (!strchr(relative, '\\') && !strchr(relative, '/')) {
			static const char* folders[] = {
				"models", "txd", "data", "audio", "text", "anim", "movies", "mp3"
			};
			for (const char* folder : folders) {
				char nested[MAX_PATH]{};
				Join(nested, folder, relative);
				Join(resolved, gDataPath, nested);
				if (Exists(resolved))
					return resolved;
			}
		}
	}
	return filename;
}
}

void Re3LoadControlSettings()
{
	Refresh();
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
	if (!readOnly || !filename || !filename[0])
		return filename;
	thread_local char resolved[MAX_PATH]{};
	return Prefer(filename, resolved);
}

FILE* Re3Fopen(const char* filename, const char* mode)
{
	const bool readOnly = mode && mode[0] == 'r' && !strchr(mode, '+');
	return fopen(Re3GameDataPath(filename, readOnly), mode);
}

FILE* Re3Fcaseopen(const char* filename, const char* mode)
{
	return Re3Fopen(filename, mode);
}
