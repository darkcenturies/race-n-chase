#pragma once
#include <filesystem>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
namespace gta2k_path {
// Compare root components using the host filesystem's case convention before
// forming a relative resource key. Windows canonicalization can change root
// spelling (e.g. Codex/codex) without identifying a different directory.
inline std::filesystem::path Relative(const std::filesystem::path& filename,const std::filesystem::path& root){
    const auto full=std::filesystem::absolute(filename).lexically_normal();
    const auto base=std::filesystem::absolute(root).lexically_normal();
    auto part=full.begin();
    for(const auto& prefix:base){
        if(part==full.end())return {};
#ifdef _WIN32
        const auto& a=prefix.native();const auto b=part->native();
        if(CompareStringOrdinal(a.c_str(),int(a.size()),b.c_str(),int(b.size()),TRUE)!=CSTR_EQUAL)return {};
#else
        if(prefix!=*part)return {};
#endif
        ++part;
    }
    std::filesystem::path result;for(;part!=full.end();++part)result/=*part;return result;
}
}
