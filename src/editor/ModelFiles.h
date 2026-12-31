#pragma once

#include <filesystem>

namespace editor
{
// Both names are relative to assets/models.
void moveModelFile(const std::filesystem::path& assets, const std::filesystem::path& from,
                   const std::filesystem::path& to);
std::filesystem::path checkedModelFile(const std::filesystem::path& assets,
                                       const std::filesystem::path& name);
}
