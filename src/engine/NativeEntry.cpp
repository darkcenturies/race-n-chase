#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cwchar>

extern "C" int WINAPI CollectionStartupWindow(int action);

// Initialize the same window and platform state the profile launcher supplies.
// A negative result tells WinMain to run the native game with its original CLI.
int CollectionStartPreset(const wchar_t *)
{
#ifndef RNC_UNIFIED
    wchar_t path[32768];
    const DWORD size = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (!size || size >= ARRAYSIZE(path)) return 1;
    wchar_t *slash = std::wcsrchr(path, L'\\');
    if (!slash) return 1;
    slash[1] = L'\0';
    if (!SetCurrentDirectoryW(path)) return 1;
#endif
    return CollectionStartupWindow(0) == 0 ? -1 : 1;
}
