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
    math::Vec3 rotationDegrees{};
    math::Vec3 scale{1, 1, 1};

    // XY, XZ and YZ terms needed for world-axis stretching of a rotated mesh.
    math::Vec3 shear{};

    bool validTransform() const
    {
        const auto finite = [](math::Vec3 v) {
            return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
        };
        return finite(position) && finite(rotationDegrees) && finite(scale) && finite(shear);
    }
};

// Source format v3, or v4 with shear. Positions are in metres. Camera angles are in radians.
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
