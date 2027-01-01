#include <windows.h>

// A legacy provider with a misleading data export, not a local query function.
__declspec(dllexport) unsigned RncQueryPlugin = 1;
__declspec(dllexport) const char* RncModuleV1(void) { return "Incompatible"; }

BOOL WINAPI DllMain(HINSTANCE dll, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH)
        SetEnvironmentVariableW(L"RNC_TEST_INCOMPATIBLE_STARTED", L"1");
    return TRUE;
}
