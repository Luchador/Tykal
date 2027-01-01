#pragma once

#include "math/Vector.h"
#include <array>
#include <map>
#include <memory>
#include <vector>

namespace tykal
{
// Shared by level primitives and imported instances. Geometry has no asset path.
struct ObjectTransform
{
    math::Vec3 position{};
    math::Vec3 rotationDegrees{};
    math::Vec3 scale{1, 1, 1};

    // XY, XZ and YZ terms needed for world-axis stretching of a rotated mesh.
    math::Vec3 shear{};

    bool validTransform() const
    {
        const auto finite = [](math::Vec3 v) {
            return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
        };
        return finite(position) && finite(rotationDegrees) && finite(scale) && finite(shear);
    }
};

// These IDs are part of the .lvl format.
enum class Shape { Plane = 0, Cube = 1, Sphere = 2, Cylinder = 3, Circle = 4, Cone = 5, Count };

// Local-space overrides keyed by the original vertex index. A placement owns
// these changes even when several instances share a GLB.
using VertexEdits = std::map<std::size_t, math::Vec3>;

struct Surface;
struct MeshState
{
    // Extruded instances own their topology. Copies share an immutable snapshot
    // until the next topology change. Position overrides stay per instance.
    std::shared_ptr<const Surface> custom;
    VertexEdits edits;
};

// Saved independently of imported assets. The anchor is the centre of the
// footprint, so changing the height keeps the primitive on the floor.
struct Primitive : MeshState
{
    Shape shape = Shape::Cube;
    ObjectTransform transform{};
    double size = 1; // Plane width, cube edge, or radius for round shapes.
    double height = 1; // Depth for planes.
    int segments = 32;
    int rings = 16; // Latitude intervals, including the polar caps.

    Primitive(Shape type = Shape::Cube, math::Vec3 base = {}, double width = 1,
              double depth = 1, int sides = 32, int intervals = 16)
        : shape(type), size(width), height(depth), segments(sides), rings(intervals)
    {
        transform.position = base + centreOffset();
    }

    math::Vec3 centreOffset() const
    {
        if (shape == Shape::Cube) return {0, size / 2, 0};
        if (shape == Shape::Sphere) return {0, size, 0};
        if (shape == Shape::Cylinder || shape == Shape::Cone) return {0, height / 2, 0};
        return {};
    }

    bool valid() const;
};

// Cached surface centred at the local origin. Vertex overrides are applied per placement.
struct Surface
{
    std::vector<math::Vec3> positions;
    std::vector<std::array<int, 3>> triangles;
    std::vector<int> faceSizes; // Consecutive triangle counts for logical faces.
    std::vector<std::array<int, 2>> looseEdges; // Edges with no incident face.
};

Surface buildLocalSurface(const Primitive& primitive);
}
