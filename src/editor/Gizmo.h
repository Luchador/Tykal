#pragma once

#include "Camera.h"
#include "TransformSettings.h"
#include "TransformOps.h"
#include "math/Transform.h"
#include "common/Level.h"
#include <algorithm>
#include <array>

namespace editor
{
enum class GizmoMode { Translate, Rotate, Scale };

inline bool supportsGizmo(const tykal::Light* light, GizmoMode mode)
{
    return !light || mode == GizmoMode::Translate ||
           (mode == GizmoMode::Rotate && light->type == tykal::LightType::Directional);
}

struct Gizmo
{
    using Vec2 = tykal::math::Vec2;
    static constexpr int segments = 96;
    struct Ring
    {
        Vec2 u, v;
        Vec2 point(int step) const
        {
            const double angle = 2 * tykal::math::pi * step / segments;
            return u * std::cos(angle) + v * std::sin(angle);
        }
        double angle(Vec2 offset) const
        {
            using namespace tykal::math;
            return std::atan2(dot(offset, v) / lengthSquared(v), dot(offset, u) / lengthSquared(u));
        }
    };
    TransformSettings settings{};
    GizmoMode mode = GizmoMode::Translate;
    std::array<Ring, 3> rings{};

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

    Gizmo() = default;
    Gizmo(const Projection& view, Vec3 origin, double uiScale,
          GizmoMode tool = GizmoMode::Translate, Vec3 rotation = {}, TransformSettings options = {})
        : settings(options), mode(tool), scale(uiScale)
    {
        using namespace tykal::math;
        const Vec3 p = view.toView(origin);
        if (p.z <= Projection::nearPlane) return;
        center = view.screen(p);
        if (!(center.x >= 0 && center.y >= 0 && center.x < 2 * view.centerX &&
              center.y < 2 * view.centerY)) return;
        depth = p.z;
        Vec3 axes[] = {axisX, axisY, axisZ};
        if (settings.local) {
            const Transform basis({}, rotation, {1, 1, 1});
            axes[0] = basis.x;
            axes[1] = basis.y;
            axes[2] = basis.z;
        }
        if (tool == GizmoMode::Rotate) {
            const Vec3 towardEye = normalized(view.eye - origin);
            const Vec3 right = normalized(cross(view.up, towardEye));
            const Vec3 up = cross(towardEye, right);
            for (int i = 0; i < 3; ++i) {
                const Vec3 normal = axes[i];
                const Vec3 major = cross(normal, towardEye);
                const double facing = dot(normal, towardEye);
                const double radius = (74 + 10 * i) * scale;
                const auto dir = lengthSquared(major) < 1e-12 ? Vec2{1, 0} :
                    normalized(Vec2{dot(major, right), -dot(major, up)});
                // Keep an edge-on ring wide enough to grab. Screen Y points down.
                const double ratio = std::copysign(std::max(0.14, std::abs(facing)), facing);
                rings[i] = {dir * radius, perpendicular(dir) * (-radius * ratio)};
            }
            return;
        }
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
        if (!depth) return -1;
        if (mode == GizmoMode::Scale && std::max(std::abs(delta.x), std::abs(delta.y)) <= 9 * scale) return 3;
        if (mode == GizmoMode::Rotate) {
            int ring = -1;
            double nearest = 7 * scale;
            if (length(delta) > 102 * scale) return -1;
            for (int i = 0; i < 3; ++i) {
                Vec2 a = rings[i].point(0);
                for (int j = 1; j <= segments; ++j) {
                    const Vec2 b = rings[i].point(j);
                    const Vec2 edge = b - a;
                    const double t = std::clamp(dot(delta - a, edge) / lengthSquared(edge), 0.0, 1.0);
                    const double error = length(delta - (a + edge * t));
                    if (error < nearest) {
                        nearest = error;
                        ring = i;
                    }
                    a = b;
                }
            }
            return ring;
        }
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

struct GizmoDrag
{
    Gizmo gizmo;
    Gizmo::Vec2 start;
    tykal::ObjectTransform initial;
    int axis;
    double factor = 1;
    double accumulated = 0;
    tykal::math::Vec3 previous = initial.rotationDegrees;

    Vec3 axisDirection() const
    {
        using namespace tykal::math;
        constexpr Vec3 axes[] = {axisX, axisY, axisZ};
        return gizmo.settings.local ?
            Transform({}, initial.rotationDegrees, {1, 1, 1}).direction(axes[axis]) : axes[axis];
    }

    Vec3 rotateVector(Vec3 v) const
    {
        const auto unit = axisDirection();
        const double c = std::cos(accumulated), s = std::sin(accumulated);
        return v * c + cross(unit, v) * s + unit * (dot(unit, v) * (1 - c));
    }

    // Objects and mesh components use the same world-space delta from mouse-down.
    Vec3 movePoint(Vec3 point, const tykal::ObjectTransform& updatedPivot) const
    {
        if (gizmo.mode == GizmoMode::Translate) return point + (updatedPivot.position - initial.position);
        const Vec3 offset = point - initial.position;
        if (gizmo.mode == GizmoMode::Rotate)
            return accumulated == 0 ? point : initial.position + rotateVector(offset);
        if (axis == 3) return factor == 1 ? point : initial.position + offset * factor;
        const auto unit = axisDirection();
        return point + unit * ((factor - 1) * dot(unit, offset));
    }

    tykal::ObjectTransform member(const tykal::ObjectTransform& original, Vec3 previousAngles,
                                  const tykal::ObjectTransform& updatedPivot) const
    {
        using namespace tykal::math;
        auto result = original;
        result.position = movePoint(original.position, updatedPivot);
        if (gizmo.mode == GizmoMode::Scale) {
            if (axis == 3) result.scale = original.scale * factor;
            else stretchAlong(result, axisDirection(), factor);
        } else if (gizmo.mode == GizmoMode::Rotate && accumulated != 0) {
            Transform basis({}, original.rotationDegrees, {1, 1, 1});
            basis.x = rotateVector(basis.x);
            basis.y = rotateVector(basis.y);
            basis.z = rotateVector(basis.z);
            result.rotationDegrees = eulerNear(basis, previousAngles);
        }
        return result;
    }

    tykal::ObjectTransform update(Gizmo::Vec2 mouse)
    {
        using namespace tykal::math;
        auto model = initial;
        const auto delta = mouse - start;
        constexpr double Vec3::*component[] = {&Vec3::x, &Vec3::y, &Vec3::z};
        if (gizmo.mode == GizmoMode::Translate) {
            const Vec3 motion = gizmo.displacement(axis, delta);
            model.position = initial.position + motion;
            const auto& options = gizmo.settings;
            if (options.snap && lengthSquared(motion) > 1e-24) {
                if (options.local) {
                    const auto direction = gizmo.handles[axis].axis;
                    model.position = initial.position + direction * options.quantize(dot(motion, direction));
                } else {
                    double& value = model.position.*component[axis];
                    value = options.quantize(value);
                }
            }
        } else if (gizmo.mode == GizmoMode::Rotate) {
            const auto& ring = gizmo.rings[axis];
            if (length(mouse - gizmo.center) > 3 * gizmo.scale) {
                const double angle = ring.angle(mouse - gizmo.center) - ring.angle(start - gizmo.center);
                // Choose the closest turn to traverse the atan2 seam continuously.
                accumulated = angle + std::round((accumulated - angle) / (2 * pi)) * 2 * pi;
            }
            model.rotationDegrees = rotateModel(initial.rotationDegrees, axis, degrees(accumulated),
                                                gizmo.settings.local, previous);
            previous = model.rotationDegrees;
        } else {
            const double distance = axis == 3 ? delta.x - delta.y : dot(delta, gizmo.handles[axis].direction);
            factor = std::exp2(std::clamp(distance / (100 * gizmo.scale), -20.0, 20.0));
            if (axis == 3) model.scale = initial.scale * factor;
            else if (gizmo.settings.local) model.scale.*component[axis] *= factor;
            else stretchWorld(model, axis, factor);
        }
        return model;
    }
};
}
