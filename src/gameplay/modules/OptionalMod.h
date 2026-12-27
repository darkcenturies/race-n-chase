#pragma once
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// Standalone policy fixtures can run without the native loader.
inline int CampaignCollectionState(const char* id)
{
#ifdef _WIN32
    using Query=int(*)(const char*);
    static const Query query=reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(nullptr),"Re3CollectionOptionalState"));
    if(query)return query(id);
#else
    (void)id;
#endif
    return -1;
}

inline bool CampaignCollectionEnabled(const char* id, bool fallback)
{
    const int selected = CampaignCollectionState(id);
    return selected < 0 ? fallback : selected != 0;
}

inline bool CampaignOptionalMod(const char* folder)
{
    const int active=CampaignCollectionState(folder);
    if(active>=0)return active!=0;
#ifdef _WIN32
    using Query=int(*)(const char*);
    const auto loader = GetModuleHandleW(L"modloader.asi");
    const auto query = loader ? reinterpret_cast<Query>(GetProcAddress(loader,"Re3ModAssetEnabled")) : nullptr;
    if(query)return query(folder)!=0;
#else
    (void)folder;
#endif
    return true;
}
