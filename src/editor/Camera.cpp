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
constexpr double nearPlane = 0.01;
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

bool Camera::project(Vec3 start, Vec3 end, int width, int height, ScreenLine& line) const
{
    if (width <= 0 || height <= 0) {
        return false;
    }
    const Vec3 f = forward();
    const Vec3 r = right();
    const Vec3 u = math::cross(r, f);
    const auto toView = [&](Vec3 p) {
        const Vec3 relative = p - eye;
        return Vec3{math::dot(relative, r), math::dot(relative, u), math::dot(relative, f)};
    };
    const Vec3 a = toView(start);
    const Vec3 b = toView(end);
    const double halfY = std::tan(verticalFov * 0.5);
    const double halfX = halfY * width / height;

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

    const auto screen = [&](double t, double& x, double& y) {
        const Vec3 point = math::lerp(a, b, t);
        const double scale = height / (2 * halfY * point.z);
        x = width * 0.5 + point.x * scale;
        y = height * 0.5 - point.y * scale;
    };
    screen(first, line.x0, line.y0);
    screen(last, line.x1, line.y1);
    return true;
}
}
