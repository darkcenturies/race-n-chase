#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <filesystem>
#include <string>
#include <cstdio>
#include <wrl/client.h>
#include <initguid.h>
#include <metahost.h>

// The public .NET hosting headers declare ICLRRuntimeHost but omit its coclass.
static constexpr CLSID RuntimeHostClass = {0x90f1a06e, 0x7712, 0x4762,
    {0x86, 0xb5, 0x7a, 0x5e, 0xba, 0x6b, 0xdb, 0x02}};

// Run before RenderWare, DirectInput or the game window are initialized.
int CollectionStartPreset(const wchar_t* engine)
{
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;
#ifdef RNC_STANDALONE
    // Every shortcut and a bare re3.exe enter the same integrated profile host.
    const bool preset = true;
    const bool embedded = true;
#else
    const bool preset = argc > 1 && wcscmp(argv[1], L"-modprof") == 0;
#ifdef INTEGRATED_BETA
    const bool embedded = preset && argc >= 3 && (!_wcsicmp(argv[2], L"GTA III Beta") ||
        !_wcsicmp(argv[2], L"GTA III Beta Story") || !_wcsicmp(argv[2], L"Clean re3"));
#endif
#endif
    bool unattended = false;
    for (int i = 1; i < argc; ++i) unattended |= wcscmp(argv[i], L"--test") == 0 || wcscmp(argv[i], L"--base-game") == 0 ||
        wcscmp(argv[i], L"--prepare-only") == 0 || wcscmp(argv[i], L"--verify-beta") == 0;
    LocalFree(argv);
#ifndef PORTABLE_BETA
    if (!preset) return -1;
#endif

    wchar_t path[32768];
    const DWORD length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (!length || length >= ARRAYSIZE(path)) return 1;
    const auto runtime = std::filesystem::path(path).parent_path();
#ifdef PORTABLE_BETA
    // Session copies have no launch library. They enter the game directly.
    std::wstring assembly = (runtime / L"modloader" / L".data" / L"BetaProfiles.dll").wstring();
    if (!preset && !std::filesystem::is_regular_file(assembly)) return -1;
#else
    std::wstring assembly = (runtime.parent_path().parent_path() / L"GTA Forever Collection.dll").wstring();
#endif
#ifdef INTEGRATED_BETA
    // LINK merges the C# module into the normal Windows executable at build time.
    if (embedded) assembly = path;
#endif
    DWORD result = 1;
    using Microsoft::WRL::ComPtr;
    ComPtr<ICLRMetaHost> meta;
    ComPtr<ICLRRuntimeInfo> runtimeInfo;
    ComPtr<ICLRRuntimeHost> host;
    HMODULE shim = LoadLibraryExW(L"mscoree.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto create = shim ? reinterpret_cast<decltype(&CLRCreateInstance)>(GetProcAddress(shim, "CLRCreateInstance")) : nullptr;
    HRESULT hr = create ? create(CLSID_CLRMetaHost, IID_PPV_ARGS(meta.GetAddressOf())) : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    if (SUCCEEDED(hr))
        hr = meta->GetRuntime(L"v4.0.30319", IID_PPV_ARGS(runtimeInfo.GetAddressOf()));
    if (SUCCEEDED(hr))
        hr = runtimeInfo->GetInterface(RuntimeHostClass, IID_PPV_ARGS(host.GetAddressOf()));
    if (SUCCEEDED(hr)) hr = host->Start();
    if (SUCCEEDED(hr))
        hr = host->ExecuteInDefaultAppDomain(assembly.c_str(), L"GtaCollection.Collection",
            L"LaunchPreset", engine, &result);
    if (FAILED(hr)) {
        wchar_t reason[80];
        swprintf_s(reason, L"Could not start the preset (HRESULT 0x%08lX).", static_cast<unsigned long>(hr));
        std::wstring message = std::wstring(reason) + L"\n" + assembly;
        if (unattended) fwprintf(stderr, L"%ls\n", message.c_str());
        else MessageBoxW(nullptr, message.c_str(), L"Game profile", MB_OK | MB_ICONERROR);
        return 1;
    }
    return static_cast<int>(result);
}
