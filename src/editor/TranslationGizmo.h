#pragma once

#include "Camera.h"
#include <algorithm>
#include <array>

namespace editor
{
struct TranslationGizmo
{
    using Vec2 = tykal::math::Vec2;
    struct Handle
    {
        Vec3 axis;
        Vec2 direction;
        double length = 0;
        double pixelsPerDepth = 0;
        double depthSlope = 0;
    };

    std::array<Handle, 3> handles{};
    Vec2 center{};
    double depth = 0;
    double scale = 1;

    TranslationGizmo() = default;
    TranslationGizmo(const Projection& view, Vec3 origin, double uiScale) : scale(uiScale)
    {
        using namespace tykal::math;
        const Vec3 p = view.toView(origin);
        if (p.z <= Projection::nearPlane) return;
        center = view.screen(p);
        if (!(center.x >= 0 && center.y >= 0 && center.x < 2 * view.centerX &&
              center.y < 2 * view.centerY)) return;
        depth = p.z;
        constexpr Vec3 axes[] = {axisX, axisY, axisZ};
        for (int i = 0; i < 3; ++i) {
            const Vec3 a = axes[i];
            const double dz = dot(a, view.forward);
            // Project the axis tangent at the pivot, including off-centre perspective.
            const Vec2 tangent{dot(a, view.right) - p.x / p.z * dz,
                               p.y / p.z * dz - dot(a, view.up)};
            const double span = length(tangent);
            if (span < 0.035) continue; // An end-on axis has no usable screen direction.
            handles[i] = {a, tangent / span, 88 * scale, view.focalLength * span, dz};
            for (int j = 0; j < i; ++j) {
                if (dot(handles[i].direction, handles[j].direction) > 0.98)
                    handles[i].length = handles[j].length - 28 * scale;
            }
        }
    }

    int hit(Vec2 mouse) const
    {
        using namespace tykal::math;
        const Vec2 delta = mouse - center;
        if (length(delta) < 8 * scale) return -1;
        int best = -1;
        double closest = 9 * scale;
        for (int i = 0; i < 3; ++i) {
            const auto& h = handles[i];
            if (!h.length) continue;
            const double along = std::clamp(dot(delta, h.direction), 8 * scale, h.length);
            const double error = length(delta - h.direction * along);
            if (error <= closest) {
                closest = error;
                best = i;
            }
        }
        return best;
    }

    // Invert perspective along the original axis. Use total displacement from
    // mouse-down so the result is independent of message rate and grab offset.
    Vec3 displacement(int axis, Vec2 delta) const
    {
        if (axis < 0 || axis >= 3 || !handles[axis].length) return {};
        const auto& h = handles[axis];
        const double pixels = tykal::math::dot(delta, h.direction);
        const double divisor = std::max(h.pixelsPerDepth * 0.05, h.pixelsPerDepth - pixels * h.depthSlope);
        double distance = pixels * depth / divisor;
        if (depth + distance * h.depthSlope < Projection::nearPlane)
            distance = (Projection::nearPlane - depth) / h.depthSlope;
        return h.axis * distance;
    }
};
}
