#include "Camera.h"
#include "math/Angles.h"

#include <algorithm>
#include <cmath>

namespace editor
{
namespace math = tykal::math;

namespace
{
constexpr double sensitivity = math::radians(0.15);
constexpr double pitchLimit = math::radians(89.0);
constexpr double speed = 1.5; // metres per second
constexpr double verticalFov = math::radians(60.0);
}

Camera::Camera()
    : yaw(std::atan2(-eye.x, eye.z)),
      pitch(std::atan2(-eye.y, math::length(math::Vec2{eye.x, eye.z})))
{
}

Vec3 Camera::forward() const
{
    return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
}

Vec3 Camera::right() const
{
    return {std::cos(yaw), 0, std::sin(yaw)};
}

void Camera::look(double dx, double dy)
{
    yaw = std::remainder(yaw + dx * sensitivity, 2 * math::pi);
    pitch = std::clamp(pitch - dy * sensitivity, -pitchLimit, pitchLimit);
}

void Camera::move(double ahead, double sideways, double up, double seconds)
{
    const Vec3 direction = forward() * ahead + right() * sideways + math::axisY * up;
    eye = eye + math::normalized(direction) * (speed * seconds);
}

Projection Camera::projection(int width, int height) const
{
    const Vec3 f = forward();
    const Vec3 r = right();
    return {eye, r, math::cross(r, f), f, height / (2 * std::tan(verticalFov * 0.5)),
            width * 0.5, height * 0.5};
}

Vec3 Projection::toView(Vec3 world) const
{
    const auto delta = world - eye;
    return {math::dot(delta, right), math::dot(delta, up), math::dot(delta, forward)};
}

math::Vec2 Projection::screen(Vec3 view) const
{
    const double scale = focalLength / view.z;
    return {centerX + view.x * scale, centerY - view.y * scale};
}

Vec3 Projection::dropPosition(double x, double y) const
{
    const auto ray = forward + right * ((x - centerX) / focalLength) + up * ((centerY - y) / focalLength);
    if (std::abs(ray.y) > 1e-8) {
        const double t = -eye.y / ray.y;
        if (t >= nearPlane) return {eye.x + t * ray.x, 0, eye.z + t * ray.z};
    }
    return eye + math::normalized(ray) * 5.0;
}

bool Camera::project(Vec3 start, Vec3 end, int width, int height, ScreenLine& line) const
{
    if (width <= 0 || height <= 0) {
        return false;
    }
    const auto view = projection(width, height);
    const Vec3 a = view.toView(start);
    const Vec3 b = view.toView(end);
    const double halfY = view.centerY / view.focalLength;
    const double halfX = view.centerX / view.focalLength;
    constexpr double nearPlane = Projection::nearPlane;

    // Keep the interval of the segment inside all five clipping planes.
    double first = 0;
    double last = 1;
    const auto clip = [&](double da, double db) {
        if (da < 0 && db < 0) {
            return false;
        }
        if (da < 0) {
            first = std::max(first, da / (da - db));
        } else if (db < 0) {
            last = std::min(last, da / (da - db));
        }
        return first <= last;
    };
    if (!clip(a.z - nearPlane, b.z - nearPlane) ||
        !clip(a.z * halfX + a.x, b.z * halfX + b.x) ||
        !clip(a.z * halfX - a.x, b.z * halfX - b.x) ||
        !clip(a.z * halfY + a.y, b.z * halfY + b.y) ||
        !clip(a.z * halfY - a.y, b.z * halfY - b.y)) {
        return false;
    }

    const auto from = view.screen(math::lerp(a, b, first));
    const auto to = view.screen(math::lerp(a, b, last));
    line = {from.x, from.y, to.x, to.y};
    return true;
}
}
