#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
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
    // Engine.cmake selects NativeEntry.cpp for builds without the managed host.
    // Every invocation here goes through the bundled profile catalog.
    bool unattended = false;
    for (int i = 1; i < argc; ++i) unattended |= wcscmp(argv[i], L"--test") == 0 || wcscmp(argv[i], L"--base-game") == 0 ||
        wcscmp(argv[i], L"--prepare-only") == 0 || wcscmp(argv[i], L"--verify-beta") == 0;
    LocalFree(argv);

    wchar_t path[32768];
    const DWORD length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (!length || length >= ARRAYSIZE(path)) return 1;
    const std::wstring assembly(path);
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
