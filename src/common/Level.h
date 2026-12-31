#pragma once

#include "Geometry.h"
#include "math/Vector.h"
#include <filesystem>
#include <string>
#include <vector>

namespace tykal
{
struct ModelInstance : ObjectTransform
{
    std::filesystem::path filename; // Relative to assets/models.

    ModelInstance() = default;
    ModelInstance(const std::filesystem::path& file, math::Vec3 origin, math::Vec3 angles = {},
                  math::Vec3 factors = {1, 1, 1}, math::Vec3 skew = {})
        : ObjectTransform{origin, angles, factors, skew}, filename(file) {}
};

// Source format v3, v4 with shear, or v5/v6 with level geometry. Positions are in metres. Camera angles are in radians.
struct Level
{
    math::Vec3 editorEye;
    double editorYaw = 0;
    double editorPitch = 0;
    std::vector<ModelInstance> models{};
    std::vector<Primitive> geometry{};
};

std::wstring levelFilename(std::wstring name);
Level readLevel(const std::filesystem::path& file);
enum class SaveMode { Create, Replace };
void writeLevel(const std::filesystem::path& file, const Level& level, SaveMode mode);
}
