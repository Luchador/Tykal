#pragma once

#include "math/Vector.h"
#include <algorithm>
#include <optional>
#include <vector>

namespace editor
{
using tykal::math::Vec2;

// Use the unnormalized area vector to reject backfaces and degenerate
// triangles before clipping, lighting or writing depth and selection IDs.
inline std::optional<tykal::math::Vec3> frontNormal(tykal::math::Vec3 a, tykal::math::Vec3 b,
                                                    tykal::math::Vec3 c, tykal::math::Vec3 toEye,
                                                    bool mirrored = false)
{
    const auto area = cross(b - a, c - a);
    const auto outward = mirrored ? -area : area;
    if (dot(outward, toEye) <= 0) return std::nullopt;
    return normalized(outward);
}

// Larger depth wins. Perspective views interpolate reciprocal camera-space Z.
struct RasterPoint
{
    Vec2 screen;
    double depth;
};

template<class Pixel>
void rasterize(const RasterPoint& a, const RasterPoint& b, const RasterPoint& c, Pixel color, int width, int height,
               std::vector<double>& depths, Pixel* pixels, int stride,
               int* instances = nullptr, int instance = -1)
{
    const auto ab = b.screen - a.screen;
    const auto ac = c.screen - a.screen;
    const double area = cross(ab, ac);
    if (!std::isfinite(area) || std::abs(area) < 1e-9) return;
    const auto xBounds = std::minmax({a.screen.x, b.screen.x, c.screen.x});
    const auto yBounds = std::minmax({a.screen.y, b.screen.y, c.screen.y});
    if (xBounds.second < 0 || yBounds.second < 0 || xBounds.first >= width || yBounds.first >= height) return;
    const int left = int(std::max(0.0, xBounds.first));
    const int right = int(std::min(width - 1.0, xBounds.second));
    const int top = int(std::max(0.0, yBounds.first));
    const int bottom = int(std::min(height - 1.0, yBounds.second));
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            const Vec2 delta = Vec2{x + 0.5, y + 0.5} - a.screen;
            const double u = cross(delta, ac) / area;
            const double v = cross(ab, delta) / area;
            if (u < -1e-8 || v < -1e-8 || u + v > 1.00000001) continue;
            const double depth = a.depth + u * (b.depth - a.depth) + v * (c.depth - a.depth);
            const auto pixel = size_t(y) * width + x;
            if (depth > depths[pixel]) {
                depths[pixel] = depth;
                if (instances) instances[pixel] = instance;
                pixels[size_t(y) * stride + x] = color;
            }
        }
    }
}
}
