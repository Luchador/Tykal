#include "Camera.h"

#include <algorithm>
#include <cmath>

namespace editor
{
namespace
{
constexpr double pi = 3.141592653589793;
constexpr double sensitivity = 0.15 * pi / 180.0;
constexpr double pitchLimit = 89.0 * pi / 180.0;
constexpr double speed = 1.5; // metres per second
constexpr double verticalFov = 60.0 * pi / 180.0;
constexpr double nearPlane = 0.01;

double dot(Vec3 a, Vec3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
}

Camera::Camera()
    : yaw(std::atan2(-eye.x, eye.z)),
      pitch(std::atan2(-eye.y, std::hypot(eye.x, eye.z)))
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
    yaw = std::remainder(yaw + dx * sensitivity, 2 * pi);
    pitch = std::clamp(pitch - dy * sensitivity, -pitchLimit, pitchLimit);
}

void Camera::move(double ahead, double sideways, double up, double seconds)
{
    const Vec3 f = forward();
    const Vec3 r = right();
    const Vec3 delta{ahead * f.x + sideways * r.x, ahead * f.y + up, ahead * f.z + sideways * r.z};
    const double length = std::sqrt(dot(delta, delta));
    if (length > 0) {
        const double scale = speed * seconds / length;
        eye.x += delta.x * scale;
        eye.y += delta.y * scale;
        eye.z += delta.z * scale;
    }
}

bool Camera::project(Vec3 start, Vec3 end, int width, int height, ScreenLine& line) const
{
    if (width <= 0 || height <= 0) {
        return false;
    }
    const Vec3 f = forward();
    const Vec3 r = right();
    const Vec3 u{-r.z * f.y, std::cos(pitch), r.x * f.y};
    const auto toView = [&](Vec3 p) {
        const Vec3 relative{p.x - eye.x, p.y - eye.y, p.z - eye.z};
        return Vec3{dot(relative, r), dot(relative, u), dot(relative, f)};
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
        const double depth = a.z + (b.z - a.z) * t;
        const double scale = height / (2 * halfY * depth);
        x = width * 0.5 + (a.x + (b.x - a.x) * t) * scale;
        y = height * 0.5 - (a.y + (b.y - a.y) * t) * scale;
    };
    screen(first, line.x0, line.y0);
    screen(last, line.x1, line.y1);
    return true;
}
}
