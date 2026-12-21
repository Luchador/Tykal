#pragma once

#include "math/Vector.h"
#include <filesystem>
#include <string>
#include <vector>

namespace tykal
{
struct ModelInstance
{
    std::filesystem::path filename; // Relative to assets/models.
    math::Vec3 position;
};

// Source format v2. Positions are in metres and angles are in radians.
struct Level
{
    math::Vec3 editorEye;
    double editorYaw = 0;
    double editorPitch = 0;
    std::vector<ModelInstance> models{};
};

std::wstring levelFilename(std::wstring name);
Level readLevel(const std::filesystem::path& file);
enum class SaveMode { Create, Replace };
void writeLevel(const std::filesystem::path& file, const Level& level, SaveMode mode);
}
