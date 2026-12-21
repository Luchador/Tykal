#include "ModelThumbnail.h"
#include "Theme.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace editor
{
namespace
{
using namespace tykal::math;

struct Point
{
    Vec2 screen;
    double depth;
};

void rasterize(const Point& a, const Point& b, const Point& c, double light, int side,
               std::vector<double>& depths, std::vector<double>& shades)
{
    const auto ab = b.screen - a.screen;
    const auto ac = c.screen - a.screen;
    const double area = cross(ab, ac);
    if (std::abs(area) < 1e-9) return;
    const int left = std::max(0, int(std::min({a.screen.x, b.screen.x, c.screen.x})));
    const int right = std::min(side - 1, int(std::max({a.screen.x, b.screen.x, c.screen.x})));
    const int top = std::max(0, int(std::min({a.screen.y, b.screen.y, c.screen.y})));
    const int bottom = std::min(side - 1, int(std::max({a.screen.y, b.screen.y, c.screen.y})));
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            const Vec2 delta = Vec2{x + 0.5, y + 0.5} - a.screen;
            const double u = cross(delta, ac) / area;
            const double v = cross(ab, delta) / area;
            if (u < -1e-8 || v < -1e-8 || u + v > 1.00000001) continue;
            const double depth = a.depth + u * (b.depth - a.depth) + v * (c.depth - a.depth);
            const int pixel = y * side + x;
            if (depth > depths[pixel]) {
                depths[pixel] = depth;
                shades[pixel] = light;
            }
        }
    }
}
}

std::vector<std::uint32_t> renderThumbnail(const tykal::Model& model, int size)
{
    if (size <= 0 || size > 1024 || model.triangles.empty()) {
        throw std::invalid_argument("Invalid preview dimensions or mesh.");
    }
    // Fit the projected bounds of the whole scene. Positive Y remains vertical.
    const auto view = normalized(Vec3{0.85, 0.82, 1});
    const auto right = normalized(cross(axisY, view));
    const auto up = cross(view, right);
    const auto key = normalized(Vec3{-0.35, 1, 0.65});
    const int side = size * 2;
    const Vec2 center{double(size), double(size)};
    std::vector<Point> points;
    points.reserve(model.positions.size());
    Vec2 lo{std::numeric_limits<double>::max(), std::numeric_limits<double>::max()};
    Vec2 hi = -lo;
    for (const auto& p : model.positions) {
        const Vec2 screen{dot(p, right), -dot(p, up)};
        points.push_back({screen, dot(p, view)});
        lo = {std::min(lo.x, screen.x), std::min(lo.y, screen.y)};
        hi = {std::max(hi.x, screen.x), std::max(hi.y, screen.y)};
    }
    const double span = std::max(hi.x - lo.x, hi.y - lo.y);
    if (span <= 0) throw std::runtime_error("The model has no visible extent.");
    for (auto& p : points) p.screen = center + (p.screen - (lo + hi) * 0.5) * (0.88 * side / span);

    std::vector<double> depths(side * side, -std::numeric_limits<double>::infinity());
    std::vector<double> shades(side * side, 0);
    for (const auto& triangle : model.triangles) {
        const auto [a, b, c] = triangle;
        const auto& p = model.positions;
        auto normal = normalized(cross(p[b] - p[a], p[c] - p[a]));
        if (dot(normal, view) < 0) normal = -normal;
        const double light = 0.37 + 0.56 * std::max(0.0, dot(normal, key)) + 0.06 * dot(normal, view);
        rasterize(points[a], points[b], points[c], light, side, depths, shades);
    }

    // Resolve four samples per pixel against the dark card background.
    std::vector<std::uint32_t> pixels(size * size);
    for (int y = 0; y < size; ++y) {
        const double bg = theme::header.r - 12.0 * y / size;
        for (int x = 0; x < size; ++x) {
            double light = 0;
            double backdrop = 0;
            const int i = 2 * (y * side + x);
            for (int j : {i, i + 1, i + side, i + side + 1}) {
                if (shades[j] == 0) backdrop += bg * 0.25;
                else light += shades[j] * 0.25;
            }
            const auto channel = [&](int value) { return std::uint32_t(backdrop + light * value + 0.5); };
            pixels[y * size + x] = 0xff000000u | (channel(223) << 16) | (channel(233) << 8) | channel(246);
        }
    }
    return pixels;
}
}
