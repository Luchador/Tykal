#pragma once

#include "Angles.h"
#include "Vector.h"

namespace tykal::math
{
// Column vectors of the linear transform. Scale locally, then rotate around
// fixed X, Y and Z axes in that order. Translation moves the exported origin.
struct Transform
{
    Vec3 x, y, z, origin;

    Transform(Vec3 position, Vec3 degreesXYZ, Vec3 scale, Vec3 shear = {}) : origin(position)
    {
        const double a = radians(degreesXYZ.x);
        const double b = radians(degreesXYZ.y);
        const double c = radians(degreesXYZ.z);
        const double sx = std::sin(a), cx = std::cos(a);
        const double sy = std::sin(b), cy = std::cos(b);
        const double sz = std::sin(c), cz = std::cos(c);
        x = Vec3{cz * cy, sz * cy, -sy};
        y = Vec3{cz * sy * sx - sz * cx, sz * sy * sx + cz * cx, cy * sx};
        z = Vec3{cz * sy * cx + sz * sx, sz * sy * cx - cz * sx, cy * cx};
        z = (z + x * shear.y + y * shear.z) * scale.z;
        y = (y + x * shear.x) * scale.y;
        x = x * scale.x;
    }

    Vec3 direction(Vec3 local) const
    {
        return x * local.x + y * local.y + z * local.z;
    }

    Vec3 point(Vec3 local) const
    {
        return origin + direction(local);
    }
};
}
