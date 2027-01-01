#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <type_traits>

// Filter incompatible binaries before their entry point or imports can run.
// Matching an export is a compatibility check, never a trust boundary.
namespace rnc::unified::detail {
using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
using Library = std::unique_ptr<std::remove_pointer_t<HMODULE>, decltype(&FreeLibrary)>;

class PluginImage {
    std::unique_ptr<const void, decltype(&UnmapViewOfFile)> view_{nullptr, UnmapViewOfFile};

    // SEC_IMAGE maps sections at their virtual addresses. Check the entire
    // requested span against a readable region in this same mapping.
    template<class T>
    const T* at(DWORD rva, size_t count = 1) const {
        if (!count || rva % alignof(T)) return nullptr;
        auto address = reinterpret_cast<uintptr_t>(view_.get()) + rva;
        auto p = reinterpret_cast<const T*>(address);
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(p, &region, sizeof(region)) || region.AllocationBase != view_.get() ||
            region.State != MEM_COMMIT || (region.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
            return nullptr;
        const auto offset = address - reinterpret_cast<uintptr_t>(region.BaseAddress);
        return (region.RegionSize - offset) / sizeof(T) >= count ? p : nullptr;
    }

public:
    explicit PluginImage(HANDLE file) {
        Handle mapping(CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE,
                                          0, 0, nullptr), CloseHandle);
        if (mapping) view_.reset(MapViewOfFile(mapping.get(), FILE_MAP_READ, 0, 0, 0));
        if (!view_) throw std::runtime_error("Expected a valid Windows x64 plugin image");
    }

    bool exports(const char* name) const {
        const auto dos = at<IMAGE_DOS_HEADER>(0);
        if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0) return false;
        const auto nt = at<IMAGE_NT_HEADERS64>(dos->e_lfanew);
        if (!nt || nt->Signature != IMAGE_NT_SIGNATURE ||
            nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
            !(nt->FileHeader.Characteristics & IMAGE_FILE_DLL) ||
            nt->FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER64) ||
            nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
            !nt->OptionalHeader.NumberOfRvaAndSizes) return false;
        const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
        if (!dir.VirtualAddress || dir.Size < sizeof(IMAGE_EXPORT_DIRECTORY)) return false;
        const auto table = at<IMAGE_EXPORT_DIRECTORY>(dir.VirtualAddress);
        if (!table || !table->AddressOfNames || !table->AddressOfNameOrdinals ||
            !table->AddressOfFunctions || table->NumberOfNames > 65536) return false;
        const auto names = at<DWORD>(table->AddressOfNames, table->NumberOfNames);
        const auto ordinals = at<WORD>(table->AddressOfNameOrdinals, table->NumberOfNames);
        const auto targets = at<DWORD>(table->AddressOfFunctions, table->NumberOfFunctions);
        if (!names || !ordinals || !targets) return false;
        const auto length = std::strlen(name) + 1;
        for (DWORD i = 0; i < table->NumberOfNames; ++i) {
            const auto candidate = at<char>(names[i], length);
            if (!candidate || std::memcmp(name, candidate, length)) continue;
            if (ordinals[i] >= table->NumberOfFunctions) return false;
            const auto rva = targets[ordinals[i]];
            // Never follow forwarded exports or accept data in place of code.
            if (!rva || (rva >= dir.VirtualAddress && rva - dir.VirtualAddress < dir.Size) ||
                !at<char>(rva)) return false;
            const auto sections = at<IMAGE_SECTION_HEADER>(
                static_cast<DWORD>(dos->e_lfanew) + DWORD(sizeof(*nt)), nt->FileHeader.NumberOfSections);
            if (!sections) return false;
            for (WORD j = 0; j < nt->FileHeader.NumberOfSections; ++j) {
                const auto& s = sections[j];
                if (rva >= s.VirtualAddress && rva - s.VirtualAddress < s.Misc.VirtualSize)
                    return (s.Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0;
            }
            return false;
        }
        return false;
    }
};

inline Library loadChecked(const std::filesystem::path& path, std::initializer_list<const char*> names) {
    // Deny replacement or writes between inspection and loading.
    auto file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot open selected plugin");
    Handle guard(file, CloseHandle);
    {
        PluginImage image(file);
        for (auto name : names)
            if (!image.exports(name))
                throw std::runtime_error(std::string("Expected x64 plugin with a local export: ") + name);
    }
    // Never search PATH, game data or the current working directory for dependencies.
    Library library(LoadLibraryExW(path.c_str(), nullptr,
                    LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32), FreeLibrary);
    if (!library) {
        const auto error = GetLastError();
        throw std::runtime_error("Cannot load plugin (Windows error " + std::to_string(error) + ")");
    }
    return library;
}
} // namespace rnc::unified::detail
