#pragma once

#include "Geometry.h"
#include "math/Vector.h"
#include <filesystem>
#include <string>
#include <vector>

namespace tykal
{
struct ModelInstance : ObjectTransform, MeshState
{
    std::filesystem::path filename; // Relative to assets/models.

    ModelInstance() = default;
    ModelInstance(const std::filesystem::path& file, math::Vec3 origin, math::Vec3 angles = {},
                  math::Vec3 factors = {1, 1, 1}, math::Vec3 skew = {})
        : ObjectTransform{origin, angles, factors, skew}, filename(file) {}
};

enum class LightType { Directional, Ambient };

struct Light
{
    LightType type = LightType::Directional;
    ObjectTransform transform{};
    math::Vec3 color{255, 255, 255};
    double intensity = 1;

    bool valid() const
    {
        const auto channel = [](double c) { return c >= 0 && c <= 255 && std::floor(c) == c; };
        return (type == LightType::Directional || type == LightType::Ambient) &&
               transform.validTransform() && channel(color.x) && channel(color.y) && channel(color.z) &&
               std::isfinite(intensity) && intensity >= 0;
    }
};

inline bool canAddLight(const std::vector<Light>& lights, LightType type)
{
    int count = 0;
    for (const auto& light : lights) if (light.type == type) ++count;
    return count < (type == LightType::Directional ? 2 : 1);
}

inline bool validLights(const std::vector<Light>& lights)
{
    if (lights.size() > 3) return false;
    int directional = 0, ambient = 0;
    for (const auto& light : lights) {
        if (!light.valid()) return false;
        if (light.type == LightType::Directional) ++directional;
        else ++ambient;
    }
    return directional <= 2 && ambient <= 1;
}

// Source format v3, v4 with shear, v5/v6 with geometry, v7 with lights, v8 with vertex edits, v9 with custom surfaces, or v10 with loose edges or empty surfaces. Positions are in metres. Camera angles are in radians.
struct Level
{
    math::Vec3 editorEye;
    double editorYaw = 0;
    double editorPitch = 0;
    std::vector<ModelInstance> models{};
    std::vector<Primitive> geometry{};
    std::vector<Light> lights{};
};

std::wstring levelFilename(std::wstring name);
Level readLevel(const std::filesystem::path& file);
// Validate a level and edit only its matching model path tokens in the original bytes.
bool rewriteModelReferences(std::string& bytes, const std::filesystem::path& from,
                            const std::filesystem::path& to);
enum class SaveMode { Create, Replace };
void writeLevel(const std::filesystem::path& file, const Level& level, SaveMode mode);
}
