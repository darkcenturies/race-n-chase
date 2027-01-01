#pragma once
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

// The managed host sets Unicode Win32 variables after the CRT starts.
// Avoid pulling Windows macros into every game object translation unit.
#if defined(_WIN32) && !defined(_INC_WINDOWS)
extern "C" __declspec(dllimport) unsigned long __stdcall
GetEnvironmentVariableW(const wchar_t*, wchar_t*, unsigned long);
#endif

namespace ModText {
// Only the launcher supplies absolute paths. Never look for a similarly named
// file in the process working directory when a profile omits a provider.
inline std::string Read(const char* key, std::size_t limit)
{
#ifdef _WIN32
    std::wstring name;
    while (*key) name += wchar_t(*key++);
    std::vector<wchar_t> path(32768);
    auto n = GetEnvironmentVariableW(name.c_str(), path.data(), 32768);
    if (!n || n >= path.size()) return {};
    const std::filesystem::path file(path.data());
#else
    const auto* path = std::getenv(key);
    if (!path || !*path) return {};
    const std::filesystem::path file(path);
#endif
    std::error_code ec;
    if (!file.is_absolute() || !std::filesystem::is_regular_file(file,ec)) return {};
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    const auto size = in.tellg();
    if (!in || size <= 0 || static_cast<std::size_t>(size) > limit) return {};
    std::string data(static_cast<std::size_t>(size), '\0');
    in.seekg(0);
    if (!in.read(data.data(), std::streamsize(data.size()))) return {};
    return data;
}
}
