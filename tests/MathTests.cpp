#include "math/Angles.h"
#include "math/Transform.h"
#include "math/Vector.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace tykal::math;

namespace
{
void check(bool ok, const char* message)
{
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

bool near(double actual, double expected)
{
    return std::abs(actual - expected) < 1e-12;
}
}

int main()
{
    const Transform yaw({1, 2, 3}, {0, 90, 0}, {2, 3, 4});
    check(near(distance(yaw.point({}), {1, 2, 3}), 0), "Pivot moved");
    check(near(distance(yaw.point({1, 1, 1}), {5, 5, 1}), 0), "Scale before Y rotation");
    const Transform xyz({}, {90, 90, 90}, {1, 1, 1});
    check(near(distance(xyz.point({1, 2, 3}), {3, 2, -1}), 0), "XYZ order");
    constexpr Vec2 v{3, 4};
    constexpr Vec3 a{1, 2, 3};
    constexpr Vec3 b{-2, 5, 1};
    constexpr Vec3 normal = cross(a, b);
    static_assert(dot(a, b) == 11);
    static_assert(normal.x == -13 && normal.y == -7 && normal.z == 9);
    static_assert(dot(normal, a) == 0 && dot(normal, b) == 0);
    static_assert(cross(axisX, axisY).z == 1 && cross(axisY, axisX).z == -1);
    static_assert(cross(axisX, -axisZ).y == 1);
    static_assert(lengthSquared(cross(a, 2 * a)) == 0);
    static_assert(dot(v, perpendicular(v)) == 0 && cross(v, perpendicular(v)) == 25);
    static_assert(cross(-v, perpendicular(v)) == -25);
    static_assert(distanceSquared(a, b) == 22 && distanceSquared(v, -v) == 100);
    static_assert(lerp(a, b, 0.5).x == -0.5 && lerp(v, 2 * v, 2).y == 12);

    check(near(length(v), 5) && near(distance(v, -v), 10), "2D lengths");
    check(near(distance(a, b), std::sqrt(22.0)), "3D distance");
    check(near(normalized(v).x, 0.6) && near(normalized(v).y, 0.8), "2D direction");
    check(near(length(normalized(a)), 1) && dot(normalized(a), a) > 0, "3D direction");
    check(lengthSquared(normalized(Vec2{})) == 0 && lengthSquared(normalized(Vec3{})) == 0,
          "Zero input must stay zero");
    check(near(radians(180), pi) && near(degrees(pi / 2), 90), "Angle conversion");
    std::cout << "Math tests passed.\n";
}
