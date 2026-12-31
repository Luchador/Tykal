#pragma once

#include "math/Vector.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace tykal
{
struct Model
{
    std::vector<math::Vec3> positions;
    std::vector<std::array<std::uint32_t, 3>> triangles;
};

// Read the static geometry of the default scene in glTF's Y-up coordinates.
bool isGlb(const std::filesystem::path& file);
Model readModel(const std::filesystem::path& file);
std::vector<std::filesystem::path> listModels(const std::filesystem::path& directory);
std::filesystem::path importModel(const std::filesystem::path& file,
                                  const std::filesystem::path& directory);
}
