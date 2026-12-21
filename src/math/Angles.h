#pragma once

namespace tykal::math
{
inline constexpr double pi = 3.14159265358979323846;

constexpr double radians(double degrees)
{
    return degrees * (pi / 180.0);
}

constexpr double degrees(double radians)
{
    return radians * (180.0 / pi);
}
}
