#include "Geometry.h"
#include "math/Angles.h"
#include <cmath>
#include <stdexcept>

namespace tykal
{
bool Primitive::valid() const
{
    return shape >= Shape::Plane && shape < Shape::Count &&
           transform.validTransform() &&
           size >= 0.001 && size <= 100000 && height >= 0.001 && height <= 100000 &&
           segments >= 3 && segments <= 128 && rings >= 2 && rings <= 64;
}

Surface buildLocalSurface(const Primitive& p)
{
    if (!p.valid()) throw std::invalid_argument("Invalid primitive dimensions or subdivision count.");
    Surface result;
    auto& points = result.positions;
    auto& faces = result.triangles;
    const auto vertex = [&](double x, double y, double z) {
        points.push_back(math::Vec3{x, y, z} - p.centreOffset());
        return int(points.size()) - 1;
    };
    const auto quad = [&](int a, int b, int c, int d) {
        result.faceSizes.push_back(2);
        faces.push_back({a, b, c});
        faces.push_back({a, c, d});
    };
    // Rings wind counterclockwise when viewed from above. Share the seam
    // vertices and reverse the bottom cap so closed shapes face outward.
    const auto bridge = [&](int low, int high, int count) {
        for (int i = 0; i < count; ++i) {
            const int j = (i + 1) % count;
            quad(low + i, low + j, high + j, high + i);
        }
    };
    if (p.shape == Shape::Cube || p.shape == Shape::Plane) {
        const double x = p.size / 2;
        const double z = p.shape == Shape::Cube ? x : p.height / 2;
        const auto rectangle = [&](double y) {
            vertex(-x, y, z);
            vertex(x, y, z);
            vertex(x, y, -z);
            vertex(-x, y, -z);
        };
        rectangle(0);
        if (p.shape == Shape::Plane) {
            quad(0, 1, 2, 3);
        } else {
            rectangle(p.size);
            quad(3, 2, 1, 0);
            bridge(0, 4, 4);
            quad(4, 5, 6, 7);
        }
        return result;
    }

    const auto ring = [&](double y, double radius) {
        const int first = int(points.size());
        for (int i = 0; i < p.segments; ++i) {
            const double angle = 2 * math::pi * i / p.segments;
            vertex(radius * std::cos(angle), y, -radius * std::sin(angle));
        }
        return first;
    };
    const auto fan = [&](int first, double y, bool up) {
        const int centre = vertex(0, y, 0);
        const bool cap = p.shape != Shape::Sphere && !(p.shape == Shape::Cone && up);
        if (cap) result.faceSizes.push_back(p.segments);
        else result.faceSizes.insert(result.faceSizes.end(), p.segments, 1);
        for (int i = 0; i < p.segments; ++i) {
            const int j = (i + 1) % p.segments;
            faces.push_back({centre, first + (up ? i : j), first + (up ? j : i)});
        }
    };
    if (p.shape == Shape::Sphere) {
        int last = 0;
        for (int i = 1; i < p.rings; ++i) {
            const double angle = math::pi * i / p.rings;
            const int next = ring(p.size * (1 - std::cos(angle)), p.size * std::sin(angle));
            if (i == 1) fan(next, 0, false);
            else bridge(last, next, p.segments);
            last = next;
        }
        fan(last, 2 * p.size, true);
    } else {
        const int base = ring(0, p.size);
        fan(base, 0, p.shape == Shape::Circle);
        if (p.shape == Shape::Cylinder) {
            const int top = ring(p.height, p.size);
            bridge(base, top, p.segments);
            fan(top, p.height, true);
        } else if (p.shape == Shape::Cone) {
            fan(base, p.height, true);
        }
    }
    return result;
}
}
