#pragma once

#include "Camera.h"
#include "Scene.h"
#include "math/Transform.h"
#include <algorithm>
#include <limits>

namespace editor
{
// Use the same world positions as the renderer. This runs once per command,
// including for objects outside the current view or behind the camera.
inline std::optional<Camera> frameSelection(const Scene& scene, const std::vector<int>& indices,
                                            const Camera& camera, int width, int height)
{
    if (width <= 0 || height <= 0) return std::nullopt;
    const auto visit = [&](auto include) {
        for (int index : indices) {
            const auto* pose = scene.pose(index);
            if (!pose) continue;
            if (scene.light(index)) {
                // Give a constant-pixel sprite a little world space for framing.
                for (auto axis : {tykal::math::axisX, tykal::math::axisY, tykal::math::axisZ}) {
                    include(pose->position + axis * 0.5);
                    include(pose->position - axis * 0.5);
                }
                continue;
            }
            const tykal::math::Transform transform(pose->position, pose->rotationDegrees, pose->scale, pose->shear);
            const std::vector<Vec3>* positions;
            if (size_t(index) < scene.instances().size()) {
                const auto* mesh = scene.mesh(scene.instances()[index].filename);
                if (!mesh) continue;
                positions = &mesh->positions;
            } else {
                positions = &scene.geometry()[size_t(index) - scene.instances().size()].surface.positions;
            }
            for (auto point : *positions) include(transform.point(point));
        }
    };

    double pitch = camera.pitchRadians();
    // A head-on horizontal view would leave floors and disks edge-on.
    if (std::abs(pitch) < tykal::math::radians(5)) {
        std::optional<double> y;
        bool flat = true;
        visit([&](Vec3 point) {
            if (!y) y = point.y;
            else if (point.y != *y) flat = false;
        });
        if (flat && y) pitch = tykal::math::radians(camera.position().y < *y ? 30 : -30);
    }

    const Camera orientation({}, camera.yawRadians(), pitch);
    const auto view = orientation.projection(width, height);
    // Leave 10% on every edge. In camera coordinates a point fits horizontally
    // when abs(point.x - eye.x) <= slopeX * (point.z - eye.z).
    const double slopeX = 0.8 * view.centerX / view.focalLength;
    const double slopeY = 0.8 * view.centerY / view.focalLength;
    constexpr double infinity = std::numeric_limits<double>::infinity();
    double left = infinity, right = -infinity, bottom = infinity, top = -infinity;
    double nearest = infinity;
    visit([&](Vec3 point) {
        const auto v = view.toView(point);
        left = std::min(left, v.x + slopeX * v.z);
        right = std::max(right, v.x - slopeX * v.z);
        bottom = std::min(bottom, v.y + slopeY * v.z);
        top = std::max(top, v.y - slopeY * v.z);
        nearest = std::min(nearest, v.z);
    });
    if (!std::isfinite(nearest)) return std::nullopt;

    // Centre between each pair of limiting planes, then take the most
    // restrictive of the horizontal, vertical and near-plane distances.
    const double z = std::min({(left - right) / (2 * slopeX), (bottom - top) / (2 * slopeY),
                               nearest - 2 * Projection::nearPlane});
    const Vec3 eye = view.right * ((left + right) / 2) + view.up * ((bottom + top) / 2) + view.forward * z;
    if (!std::isfinite(eye.x) || !std::isfinite(eye.y) || !std::isfinite(eye.z)) return std::nullopt;
    return Camera(eye, camera.yawRadians(), pitch);
}

inline Camera zoomStep(const Camera& from, const Camera& to, double seconds)
{
    constexpr double duration = 0.35;
    if (seconds >= duration) return to;
    const double t = std::max(0.0, seconds / duration);
    const double eased = t * t * (3 - 2 * t);
    return Camera(tykal::math::lerp(from.position(), to.position(), eased), from.yawRadians(),
                  from.pitchRadians() + (to.pitchRadians() - from.pitchRadians()) * eased);
}
}
