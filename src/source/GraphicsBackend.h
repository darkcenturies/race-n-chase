#pragma once
#include <filesystem>
// D3D9 hosts select their renderer by executable name, before the first API call.
void Gta2kPrepareGraphicsBackend(const std::filesystem::path& root);
