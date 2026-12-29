#pragma once

#include "math/Vector.h"
#include <array>
#include <vector>

namespace tykal
{
// These IDs are part of the .lvl format.
enum class Shape { Plane = 0, Cube = 1, Sphere = 2, Cylinder = 3, Circle = 4, Cone = 5, Count };

// Saved independently of imported assets. The anchor is the centre of the
// footprint, so changing the height keeps the primitive on the floor.
struct Primitive
{
    Shape shape = Shape::Cube;
    math::Vec3 anchor{};
    double size = 1; // Plane width, cube edge, or radius for round shapes.
    double height = 1; // Depth for planes.
    int segments = 32;
    int rings = 16; // Latitude intervals, including the polar caps.

    bool valid() const;
};

// Cached world-space surface. Only the parameters above go into a .lvl.
struct Surface
{
    std::vector<math::Vec3> positions;
    std::vector<std::array<int, 3>> triangles;
};

Surface buildSurface(const Primitive& primitive);
}
