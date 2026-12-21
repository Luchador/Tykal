#pragma once

#include "math/Vector.h"
#include <filesystem>
#include <string>

namespace tykal
{
// Source format v1. Positions are in metres and angles are in radians.
struct Level
{
    math::Vec3 editorEye;
    double editorYaw = 0;
    double editorPitch = 0;
};

std::wstring levelFilename(std::wstring name);
Level readLevel(const std::filesystem::path& file);
enum class SaveMode { Create, Replace };
void writeLevel(const std::filesystem::path& file, const Level& level, SaveMode mode);
}
