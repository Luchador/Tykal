#pragma once

#include "Camera.h"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace editor
{
// Draw a reference plane without writing to the depth or picking buffers.
// With a Y-up camera and no roll, the ground depth is constant along each row.
inline void drawGrid(const Projection& view, double spacing, double uiScale,
                     int width, int height, const std::vector<double>& depths,
                     std::uint32_t* pixels, int stride)
{
    if (std::abs(view.eye.y) < 1e-9 || spacing <= 0) return;
    const double radius = 0.56 * uiScale + 0.5;
    for (int y = 0; y < height; ++y) {
        const double v = (view.centerY - (y + 0.5)) / view.focalLength;
        const Vec3 ray = view.forward + view.up * v;
        if (std::abs(ray.y) < 1e-12) continue;
        const double depth = -view.eye.y / ray.y;
        if (!(depth >= Projection::nearPlane)) continue;
        const double cells = depth / (view.focalLength * spacing);
        // Fade before the cells become too small to resolve.
        if (cells >= 0.5) continue;
        const double fade = std::min(1.0, (0.5 - cells) * 3);
        const double dx = view.right.x * cells;
        const double dz = view.right.z * cells;
        const double startX = (view.eye.x + depth * ray.x) / spacing;
        const double startZ = (view.eye.z + depth * ray.z) / spacing;
        const double slope = view.up.y / (view.focalLength * ray.y);
        const double dyX = depth / spacing * ray.x * slope - cells * view.up.x;
        const double dyZ = depth / spacing * ray.z * slope - cells * view.up.z;
        const auto line = [radius](double coordinate, double horizontal, double vertical) {
            const double separation = std::abs(coordinate - std::floor(coordinate + 0.5));
            const double gradient2 = horizontal * horizontal + vertical * vertical;
            if (separation * separation >= radius * radius * gradient2 || gradient2 >= 0.25) return 0.0;
            const double gradient = std::sqrt(gradient2);
            return std::min(1.0, radius - separation / gradient) * std::min(1.0, (0.5 - gradient) * 3);
        };
        const double inverse = 1.0 / depth;
        for (int x = 0; x < width; ++x) {
            if (!depths.empty() && depths[size_t(y) * width + x] >= inverse * (1.0 - 1e-7)) continue;
            const double u = x + 0.5 - view.centerX;
            const double coverage = std::max(line(startX + dx * u, dx, dyX + dx * u * slope),
                                             line(startZ + dz * u, dz, dyZ + dz * u * slope));
            if (!(coverage > 0)) continue;
            auto& pixel = pixels[size_t(y) * stride + x];
            const auto alpha = unsigned(coverage * fade * 76);
            const auto blend = [&](unsigned channel) {
                return (((pixel >> channel) & 255) * (256 - alpha) + 158 * alpha) >> 8;
            };
            pixel = 0xff000000u | (blend(16) << 16) | (blend(8) << 8) | blend(0);
        }
    }
}
}
