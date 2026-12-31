#pragma once

#include "common/Level.h"
#include "math/Transform.h"

namespace editor
{
// Recover Rz * Ry * Rx angles near the previous display values. Equivalent
// Euler triples otherwise jump by 180 degrees as a ring crosses a pole.
inline tykal::math::Vec3 eulerNear(const tykal::math::Transform& basis, tykal::math::Vec3 reference)
{
    using namespace tykal::math;
    const double cy = std::hypot(basis.x.x, basis.x.y);
    const double pitch = degrees(std::atan2(-basis.x.z, cy));
    const auto closest = [](double value, double ref) {
        const double result = value + 360 * std::round((ref - value) / 360);
        return std::abs(result) < 1e-12 ? 0.0 : result;
    };
    if (cy < 1e-10) {
        const double x = degrees(std::atan2(-basis.z.y, basis.y.y)) +
                         (pitch > 0 ? reference.z : -reference.z);
        return {closest(x, reference.x), closest(pitch, reference.y), reference.z};
    }
    const double x = degrees(std::atan2(basis.y.z, basis.z.z));
    const double z = degrees(std::atan2(basis.x.y, basis.x.x));
    const auto candidate = [&](double a, double b, double c) {
        return Vec3{closest(a, reference.x), closest(b, reference.y), closest(c, reference.z)};
    };
    const auto first = candidate(x, pitch, z);
    const auto second = candidate(x + 180, 180 - pitch, z + 180);
    return distanceSquared(first, reference) <= distanceSquared(second, reference) ? first : second;
}

inline tykal::math::Vec3 rotateModel(tykal::math::Vec3 angles, int axis, double amount, bool local,
                                     tykal::math::Vec3 previous)
{
    using namespace tykal::math;
    if (amount == 0) return angles;
    constexpr Vec3 axes[] = {axisX, axisY, axisZ};
    const Vec3 unit{1, 1, 1};
    const Transform initial({}, angles, unit);
    const Transform delta({}, axes[axis] * amount, unit);
    const auto& left = local ? initial : delta;
    const auto& right = local ? delta : initial;
    auto result = right;
    result.x = left.direction(right.x);
    result.y = left.direction(right.y);
    result.z = left.direction(right.z);
    return eulerNear(result, previous);
}

// A nonuniform world stretch can turn a rotated box into a parallelepiped.
// Factor the stretched basis as rotation * upper triangular shear * scale.
// Factoring before the original scale preserves mirrored and zero-sized axes.
inline void stretchAlong(tykal::ObjectTransform& model, tykal::math::Vec3 direction, double factor)
{
    using namespace tykal::math;
    if (factor == 1) return;
    const auto stretch = [&](Vec3 v) { return v + direction * ((factor - 1) * dot(direction, v)); };
    Transform frame({}, model.rotationDegrees, {1, 1, 1}, model.shear);
    const auto a = stretch(frame.x);
    const auto b = stretch(frame.y);
    const auto c = stretch(frame.z);
    frame.x = normalized(a);
    frame.z = normalized(cross(a, b));
    frame.y = cross(frame.z, frame.x);
    const double sy = dot(frame.y, b);
    const double sz = dot(frame.z, c);
    const auto clean = [](double v) { return std::abs(v) < 1e-12 ? 0.0 : v; };
    model.shear = {clean(dot(frame.x, b) / sy), clean(dot(frame.x, c) / sz), clean(dot(frame.y, c) / sz)};
    model.scale = {model.scale.x * length(a), model.scale.y * sy, model.scale.z * sz};
    model.rotationDegrees = eulerNear(frame, model.rotationDegrees);
}

inline void stretchWorld(tykal::ObjectTransform& model, int axis, double factor)
{
    using namespace tykal::math;
    constexpr Vec3 axes[] = {axisX, axisY, axisZ};
    stretchAlong(model, axes[axis], factor);
}
}
