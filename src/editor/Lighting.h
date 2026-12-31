#pragma once

#include "common/Level.h"
#include "math/Transform.h"
#include <algorithm>
#include <array>

namespace editor
{
// Rays travel along local -Y. For diffuse shading we need the opposite vector.
inline tykal::math::Vec3 towardLight(const tykal::Light& light)
{
    return tykal::math::Transform({}, light.transform.rotationDegrees, {1, 1, 1}).y;
}

class Lighting
{
    using Vec3 = tykal::math::Vec3;
    struct Sun { Vec3 toward, color; double intensity; };
    std::array<Sun, 2> suns{};
    int count = 0;
    Vec3 ambient{};
    bool useDefault;
public:
    explicit Lighting(const std::vector<tykal::Light>& lights) : useDefault(lights.empty())
    {
        for (const auto& light : lights) {
            if (light.type == tykal::LightType::Ambient) ambient = light.color * light.intensity;
            else if (count < 2) suns[count++] = {towardLight(light), light.color, light.intensity};
        }
    }

    Vec3 shade(Vec3 normal) const
    {
        if (useDefault) {
            static const Vec3 key = tykal::math::normalized(Vec3{-0.35, 1, 0.65});
            const double light = 0.42 + 0.48 * dot(normal, key) + 0.10 * std::abs(normal.y);
            return Vec3{223, 233, 246} * std::clamp(light, 0.31, 1.0);
        }
        Vec3 result = ambient;
        for (int i = 0; i < count; ++i) {
            const auto& sun = suns[i];
            const double diffuse = std::clamp(dot(normal, sun.toward), 0.0, 1.0);
            result = result + sun.color * (diffuse * sun.intensity);
        }
        return result;
    }
};
}
